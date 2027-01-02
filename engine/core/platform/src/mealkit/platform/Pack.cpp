// Pack files (platform/Pack.h): writing for the cook step, mounting and lookup for platform/Paths.cpp and the OS file functions.
#include "mealkit/platform/Pack.h"

#include "mealkit/core/Compress.h"
#include "mealkit/core/Hash.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Version.h"
#include "mealkit/platform/Paths.h"

#include <zstd.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <set>

namespace mealkit {
namespace {

constexpr char kMagic[8] = {'M', 'K', 'P', 'A', 'K', 0, 0, 0};
constexpr u32 kVersion = 3; // 3: zstd entries (2: chunk files; 1 and 2 read the same)
constexpr u32 kCompressed = 1; // LZ4 (packs of version 1 and 2)
constexpr u32 kZstd = 2;
constexpr int kZstdLevel = 19; // cook time only; decompression speed doesn't depend on it
constexpr u32 kChunkShift = 16; // flags bits 16-31: chunk file number, 0 = in the pack

struct Header {
    char magic[8];
    u32 version;
    u32 count;
    u64 tableOffset;
    u64 contentHash;
};
static_assert(sizeof(Header) == 32);

struct Entry {
    u64 offset = 0;
    u32 stored = 0, size = 0, flags = 0;
};

struct Chunk {
    std::string file;
    FILE* f = nullptr;   // opened on the first read from it
    bool failed = false; // missing or download failed: its entries read as missing
};

struct Mounted {
    std::string file;
    FILE* f = nullptr;
    std::vector<Chunk> chunks; // chunk n is chunks[n - 1]
    u64 hash = 0;
    PackManifest manifest;
    unsigned long long time = 0;
    std::map<std::string, Entry> entries; // relative path → entry
    std::set<std::string> folders;        // relative folders ("assets", "assets/ui")
};

struct State {
    std::mutex mutex; // the lists below: reads can come from the audio thread (clips) and job workers
    std::mutex reading; // the files' positions. Apart, so that a lookup doesn't wait for a large file that a worker reads
    std::shared_mutex open; // held shared from finding an entry until it is read, so that nothing closes its file in between. Taken under `mutex`
    std::string root;
    std::vector<std::unique_ptr<Mounted>> packs;
};
State& state() {
    static State s;
    return s;
}

std::string normalize(std::string p) {
    std::replace(p.begin(), p.end(), '\\', '/');
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    return p;
}

// Full path → path relative to the root, or false if outside it
bool relative(const std::string& path, std::string& out) {
    const State& s = state();
    if (s.packs.empty()) return false;
    const std::string p = normalize(path);
    if (p.size() <= s.root.size() || p.compare(0, s.root.size(), s.root) != 0 || p[s.root.size()] != '/') return false;
    out = p.substr(s.root.size() + 1);
    return true;
}

const Entry* find(const std::string& path, const Mounted** owner) {
    std::string rel;
    if (!relative(path, rel)) return nullptr;
    const State& s = state();
    for (size_t i = s.packs.size(); i-- > 0;) {
        auto it = s.packs[i]->entries.find(rel);
        if (it != s.packs[i]->entries.end()) {
            if (owner) *owner = s.packs[i].get();
            return &it->second;
        }
    }
    return nullptr;
}

u64 hashItems(const std::vector<std::pair<const std::string*, const std::string*>>& items) {
    Hasher h;
    for (const auto& [path, bytes] : items) {
        h.bytes(path->data(), path->size());
        h.add(static_cast<u64>(bytes->size()));
        h.bytes(bytes->data(), bytes->size());
    }
    return h.value;
}

} // namespace

// "dir/game.pak" → "dir/game" (chunk files are <stem>.<n>.chunk)
static std::string packStem(const std::string& pack) {
    return pack.size() > 4 && pack.compare(pack.size() - 4, 4, ".pak") == 0 ? pack.substr(0, pack.size() - 4) : pack;
}

std::string packChunkFile(const std::string& pack, u32 n) { return packStem(pack) + "." + std::to_string(n) + ".chunk"; }

void PackWriter::add(const std::string& path, std::string_view bytes, bool compress, u32 chunk) {
    const std::string p = normalize(path);
    for (Item& i : m_items)
        if (i.path == p) {
            i.bytes.assign(bytes);
            i.compress = compress;
            i.chunk = chunk;
            return;
        }
    m_items.push_back({p, std::string(bytes), compress, chunk});
}

u64 PackWriter::bytes() const {
    u64 n = 0;
    for (const Item& i : m_items) n += i.bytes.size();
    return n;
}

u64 PackWriter::contentHash() const {
    std::vector<const Item*> sorted;
    for (const Item& i : m_items) sorted.push_back(&i);
    std::sort(sorted.begin(), sorted.end(), [](const Item* a, const Item* b) { return a->path < b->path; });
    std::vector<std::pair<const std::string*, const std::string*>> items;
    for (const Item* i : sorted) items.emplace_back(&i->path, &i->bytes);
    return hashItems(items);
}

bool PackWriter::write(const std::string& file, std::string& error) const {
    std::vector<const Item*> sorted;
    for (const Item& i : m_items) sorted.push_back(&i);
    std::sort(sorted.begin(), sorted.end(), [](const Item* a, const Item* b) { return a->path < b->path; });

    std::string out(sizeof(Header), '\0');
    std::map<u32, std::string> chunks; // chunk number → its bytes
    std::string table;
    const auto put = [&table](const void* p, size_t n) { table.append(static_cast<const char*>(p), n); };
    for (const Item* i : sorted) {
        if (i->bytes.size() > 0xFFFFFFFFu) return error = i->path + " is over 4 GB", false;
        if (i->chunk > 0xFFFFu) return error = i->path + ": chunk number over 65535", false;
        std::string& data = i->chunk ? chunks[i->chunk] : out;
        Entry e;
        e.offset = data.size();
        e.size = static_cast<u32>(i->bytes.size());
        std::string packed;
        if (i->compress && !i->bytes.empty()) {
            packed.resize(ZSTD_compressBound(i->bytes.size()));
            const size_t n = ZSTD_compress(packed.data(), packed.size(), i->bytes.data(), i->bytes.size(), kZstdLevel);
            packed.resize(ZSTD_isError(n) ? 0 : n);
        }
        if (!packed.empty() && packed.size() < i->bytes.size()) { // stored as is when compression doesn't help
            e.flags = kZstd;
            e.stored = static_cast<u32>(packed.size());
            data.append(reinterpret_cast<const char*>(packed.data()), packed.size());
        } else {
            e.stored = e.size;
            data += i->bytes;
        }
        e.flags |= i->chunk << kChunkShift;
        const u32 len = static_cast<u32>(i->path.size());
        put(&len, 4);
        put(i->path.data(), len);
        put(&e.offset, 8);
        put(&e.stored, 4);
        put(&e.size, 4);
        put(&e.flags, 4);
    }
    Header hd{};
    std::memcpy(hd.magic, kMagic, sizeof(kMagic));
    hd.version = kVersion;
    hd.count = static_cast<u32>(sorted.size());
    hd.tableOffset = out.size();
    hd.contentHash = contentHash();
    std::memcpy(out.data(), &hd, sizeof(hd));
    out += table;
    const std::string folder = parentDirectory(file);
    if (!folder.empty()) createDirectories(folder);
    if (!writeTextFile(file, out)) return error = "cannot write " + file, false;
    // Chunk files: older ones of this pack go first (a cook with fewer chunks leaves none behind)
    const std::string dir = folder.empty() ? std::string(".") : folder;
    const std::string prefix = fileName(packStem(file)) + ".";
    for (const std::string& f : listFiles(dir, ".chunk"))
        if (f.compare(0, prefix.size(), prefix) == 0) removeFile(dir + "/" + f);
    for (const auto& [n, bytes] : chunks)
        if (!writeTextFile(packChunkFile(file, n), bytes)) return error = "cannot write " + packChunkFile(file, n), false;
    return true;
}

#if !defined(__EMSCRIPTEN__) || defined(MEALKIT_WEB_HEADLESS)
bool downloadGamePack(const std::string&, std::string&) { return true; } // the pack is next to the exe
void prefetchChunks(const std::vector<std::string>&) {}                // the chunk files are next to it too
bool fetchChunk(const std::string& file) { return fileExists(file); }
#endif

namespace {
// "0.9.53" → {0, 9, 53}; false if it isn't dotted numbers
bool parseDotted(const std::string& v, std::vector<u32>& out) {
    size_t i = 0;
    while (true) {
        size_t j = i;
        u64 n = 0;
        while (j < v.size() && v[j] >= '0' && v[j] <= '9' && j - i < 9) n = n * 10 + static_cast<u64>(v[j++] - '0');
        if (j == i || (j < v.size() && v[j] != '.')) return false;
        out.push_back(static_cast<u32>(n));
        if (j == v.size()) return true;
        i = j + 1;
    }
}
} // namespace

bool validPackId(const std::string& id) {
    if (id.empty() || id.size() > 48) return false;
    for (char c : id)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) return false;
    return true;
}

bool engineAtLeast(const std::string& engineVersion, const std::string& required) {
    std::vector<u32> have, need;
    if (!parseDotted(required, need)) return false;
    if (!parseDotted(engineVersion, have)) return true; // an engine that doesn't say its version (0.0.0 test builds) isn't blocked
    for (size_t i = 0; i < std::max(have.size(), need.size()); ++i) {
        const u32 a = i < have.size() ? have[i] : 0, b = i < need.size() ? need[i] : 0;
        if (a != b) return a > b;
    }
    return true;
}

bool readPackManifest(const std::string& packFile, PackManifest& out, std::string& error) {
    std::string stem = normalize(packFile);
    stem = stem.substr(stem.find_last_of('/') == std::string::npos ? 0 : stem.find_last_of('/') + 1);
    if (stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".pak") == 0) stem.resize(stem.size() - 4);
    return readManifestFile(packFile + ".info", stem, out, error);
}

bool readManifestFile(const std::string& infoFile, const std::string& defaultId, PackManifest& out, std::string& error) {
    out = PackManifest{};
    out.id = defaultId;
    FILE* f = std::fopen(infoFile.c_str(), "rb"); // plain disk: the manifest is never inside a pack
    if (!f) return true;
    std::string text;
    char buf[1024];
    for (size_t n; (n = std::fread(buf, 1, sizeof(buf), f)) > 0 && text.size() < 16384;) text.append(buf, n);
    std::fclose(f);
    const auto fail = [&](size_t line, const std::string& why) {
        error = infoFile + ":" + std::to_string(line) + ": " + why;
        return false;
    };
    size_t line = 0;
    for (size_t pos = 0; pos <= text.size();) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string l = text.substr(pos, end - pos);
        pos = end + 1;
        ++line;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const auto trim = [](std::string s) {
            const size_t a = s.find_first_not_of(" \t");
            if (a == std::string::npos) return std::string();
            return s.substr(a, s.find_last_not_of(" \t") - a + 1);
        };
        l = trim(l);
        if (l.empty() || l[0] == '#') continue;
        const size_t eq = l.find('=');
        if (eq == std::string::npos) return fail(line, "missing '='");
        const std::string key = trim(l.substr(0, eq)), value = trim(l.substr(eq + 1));
        if (key == "id") {
            if (!validPackId(value)) return fail(line, "id must be 1-48 letters, digits, _ . -");
            out.id = value;
        } else if (key == "version") {
            if (value.size() > 24) return fail(line, "version is longer than 24 characters");
            out.version = value;
        } else if (key == "title") {
            out.title = value.substr(0, 96);
        } else if (key == "order") {
            char* tail = nullptr;
            const long v = std::strtol(value.c_str(), &tail, 10);
            if (value.empty() || *tail != 0 || v < -100000 || v > 100000) return fail(line, "order must be an integer");
            out.order = static_cast<i32>(v);
        } else if (key == "requires") {
            if (std::vector<u32> parts; !parseDotted(value, parts)) return fail(line, "requires must be a dotted version like 0.9");
            out.needsEngine = value;
        } else if (key == "needs") {
            for (size_t at = 0; at <= value.size();) {
                size_t comma = value.find(',', at);
                if (comma == std::string::npos) comma = value.size();
                const std::string item = trim(value.substr(at, comma - at));
                at = comma + 1;
                if (item.empty()) continue;
                PackNeed need;
                const size_t ge = item.find(">=");
                need.id = trim(item.substr(0, ge));
                if (ge != std::string::npos) need.minVersion = trim(item.substr(ge + 2));
                if (!validPackId(need.id)) return fail(line, "needs: \"" + need.id + "\" is not a mod id");
                if (!need.minVersion.empty())
                    if (std::vector<u32> parts; !parseDotted(need.minVersion, parts)) return fail(line, "needs: the version after >= must be dotted numbers like 1.2");
                if (need.id == out.id) return fail(line, "needs: a mod can't need itself");
                out.needs.push_back(std::move(need));
            }
        } // unknown keys are ignored: a newer manifest still loads
    }
    if (!out.needsEngine.empty() && !engineAtLeast(MEALKIT_VERSION, out.needsEngine))
        return error = infoFile + " needs engine " + out.needsEngine + " (this is " + MEALKIT_VERSION + ")", false;
    return true;
}

std::vector<PackManifest> mountedPackManifests() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::vector<PackManifest> out;
    for (const auto& m : s.packs) out.push_back(m->manifest);
    return out;
}

std::vector<std::vector<std::string>> mountedPackEntries() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::vector<std::vector<std::string>> out;
    for (const auto& m : s.packs) {
        out.emplace_back();
        for (const auto& [path, entry] : m->entries) out.back().push_back(path); // std::map: sorted
    }
    return out;
}

bool mountPack(const std::string& file, std::string& error, std::string_view onlyUnder) {
    auto m = std::make_unique<Mounted>();
    m->file = file;
    if (!readPackManifest(file, m->manifest, error)) return false;
    m->time = fileWriteTime(file);
    m->f = openFile(file, "rb"); // before taking the lock: openFile asks the pack lookup too
    if (!m->f) return error = "cannot open " + file, false;
    const auto fail = [&](const char* why) {
        fclose(m->f);
        error = file + ": " + why;
        return false;
    };
    Header hd{};
    if (fread(&hd, sizeof(hd), 1, m->f) != 1 || std::memcmp(hd.magic, kMagic, sizeof(kMagic)) != 0) return fail("not a MealKit pack");
    if (hd.version < 1 || hd.version > kVersion) return fail("pack of another engine version (cook it again)");
    fseek(m->f, 0, SEEK_END);
    const long end = ftell(m->f);
    if (end < 0 || hd.tableOffset > static_cast<u64>(end)) return fail("damaged pack");
    std::string table(static_cast<size_t>(static_cast<u64>(end) - hd.tableOffset), '\0');
    fseek(m->f, static_cast<long>(hd.tableOffset), SEEK_SET);
    if (!table.empty() && fread(table.data(), 1, table.size(), m->f) != table.size()) return fail("damaged pack");
    size_t p = 0;
    const auto get = [&](void* dst, size_t n) {
        if (p + n > table.size()) return false;
        std::memcpy(dst, table.data() + p, n);
        p += n;
        return true;
    };
    for (u32 i = 0; i < hd.count; ++i) {
        u32 len = 0;
        if (!get(&len, 4) || p + len > table.size()) return fail("damaged pack table");
        std::string path = table.substr(p, len);
        p += len;
        Entry e;
        if (!get(&e.offset, 8) || !get(&e.stored, 4) || !get(&e.size, 4) || !get(&e.flags, 4)) return fail("damaged pack table");
        const u32 chunk = hd.version >= 2 ? e.flags >> kChunkShift : 0;
        if (hd.version < 2) e.flags &= kCompressed;
        if ((e.flags & (kCompressed | kZstd)) == (kCompressed | kZstd) || (hd.version < 3 && (e.flags & kZstd))) return fail("damaged pack table");
        if (chunk == 0 && e.offset + e.stored > hd.tableOffset) return fail("damaged pack table");
        if (chunk > m->chunks.size()) m->chunks.resize(chunk);
        if (!onlyUnder.empty() && path.compare(0, onlyUnder.size(), onlyUnder) != 0) continue; // outside the allowed folder: not mounted
        for (size_t slash = path.find('/'); slash != std::string::npos; slash = path.find('/', slash + 1))
            m->folders.insert(path.substr(0, slash));
        m->entries.emplace(std::move(path), e);
    }
    m->hash = hd.contentHash;
    std::vector<std::string> chunkFiles;
    for (size_t n = 0; n < m->chunks.size(); ++n) chunkFiles.push_back(m->chunks[n].file = packChunkFile(file, static_cast<u32>(n + 1)));

    {
        State& s = state();
        std::lock_guard lock(s.mutex);
        if (s.packs.empty()) s.root = normalize(parentDirectory(file));
        s.packs.push_back(std::move(m));
    }
    if (!chunkFiles.empty()) prefetchChunks(chunkFiles);
    return true;
}

void unmountPacks() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::lock_guard open(s.open);
    for (auto& m : s.packs) {
        fclose(m->f);
        for (Chunk& c : m->chunks)
            if (c.f) fclose(c.f);
    }
    s.packs.clear();
    s.root.clear();
}

bool packsMounted() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return !s.packs.empty();
}

const std::string& packRoot() { return state().root; }

u64 mountedPackHash() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    Hasher h;
    for (const auto& m : s.packs) h.add(m->hash);
    return s.packs.empty() ? 0 : s.packs.size() == 1 ? s.packs[0]->hash : h.value;
}

namespace pack {

bool isFile(const std::string& path) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return find(path, nullptr) != nullptr;
}

bool isDirectory(const std::string& path) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    if (s.packs.empty()) return false;
    if (normalize(path) == s.root) return true;
    std::string rel;
    if (!relative(path, rel)) return false;
    for (const auto& m : s.packs)
        if (m->folders.count(rel)) return true;
    return false;
}

namespace {
// The stored bytes of an entry, the first `most` of one that isn't compressed. Decompressing is for the caller, without a lock
bool readStored(const std::string& path, size_t most, Entry& entry, std::string& stored) {
    State& s = state();
    std::unique_lock lock(s.mutex);
    const Mounted* m = nullptr;
    const Entry* e = find(path, &m);
    if (!e) return false;
    FILE* f = m->f;
    if (const u32 n = e->flags >> kChunkShift) {
        Chunk& c = const_cast<Mounted*>(m)->chunks[n - 1];
        if (!c.f) {
            if (c.failed) return false;
            // Fetched and opened without the lock: the browser waits for the download here, and openFile asks the pack lookup
            const std::string file = c.file;
            lock.unlock();
            FILE* opened = fetchChunk(file) ? openFile(file, "rb") : nullptr;
            lock.lock();
            e = find(path, &m); // the same pack (unmounting happens only at exit)
            if (!e) {
                if (opened) fclose(opened);
                return false;
            }
            Chunk& again = const_cast<Mounted*>(m)->chunks[n - 1];
            if (again.f) {
                if (opened) fclose(opened); // another thread opened it meanwhile
            } else if (opened) {
                again.f = opened;
                MEALKIT_INFO("Pack: %s opened for %s", fileName(file).c_str(), path.c_str());
            } else {
                again.failed = true;
                MEALKIT_WARN("Pack: cannot read %s", file.c_str());
                return false;
            }
        }
        f = const_cast<Mounted*>(m)->chunks[n - 1].f;
    }
    entry = *e;
    std::shared_lock open(s.open);
    lock.unlock();
    const bool whole = (entry.flags & (kZstd | kCompressed)) != 0;
    stored.resize(whole ? entry.stored : std::min<size_t>(entry.stored, most));
    std::lock_guard reading(s.reading);
    return fseek(f, static_cast<long>(entry.offset), SEEK_SET) == 0 && (stored.empty() || fread(stored.data(), 1, stored.size(), f) == stored.size());
}
} // namespace

bool readStart(const std::string& path, size_t bytes, std::string& out) {
    Entry e;
    std::string stored;
    if (!readStored(path, bytes, e, stored)) return false;
    if (e.flags & kZstd) {
        if (ZSTD_getFrameContentSize(stored.data(), stored.size()) != e.size) return false; // before allocating what a damaged table claims
        out.resize(std::min<size_t>(e.size, bytes));
        if (out.size() == e.size) return ZSTD_decompress(out.data(), out.size(), stored.data(), stored.size()) == e.size;
        ZSTD_DStream* const stream = ZSTD_createDStream();
        ZSTD_inBuffer in{stored.data(), stored.size(), 0};
        ZSTD_outBuffer to{out.data(), out.size(), 0};
        size_t left = stream ? 1 : 0;
        while (left != 0 && !ZSTD_isError(left) && to.pos < to.size) {
            const size_t before = in.pos + to.pos;
            left = ZSTD_decompressStream(stream, &to, &in);
            if (in.pos + to.pos == before) break;
        }
        ZSTD_freeDStream(stream);
        return to.pos == to.size;
    }
    if (!(e.flags & kCompressed)) {
        out = std::move(stored);
        return true;
    }
    std::vector<u8> raw;
    if (!decompressBytes(reinterpret_cast<const u8*>(stored.data()), e.stored, e.size, raw)) return false;
    out.assign(reinterpret_cast<const char*>(raw.data()), std::min(raw.size(), bytes));
    return true;
}

bool read(const std::string& path, std::string& out) { return readStart(path, SIZE_MAX, out); }

bool list(const std::string& directory, bool directories, const char* extension, std::vector<std::string>& out) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    if (s.packs.empty()) return false;
    std::string rel;
    const bool atRoot = normalize(directory) == s.root;
    if (!atRoot && !relative(directory, rel)) return false;
    const std::string prefix = atRoot ? std::string() : rel + "/";
    bool found = atRoot;
    std::set<std::string> names;
    for (const auto& m : s.packs) {
        if (!atRoot && m->folders.count(rel)) found = true;
        const auto collect = [&](const std::string& p) {
            if (p.compare(0, prefix.size(), prefix) != 0) return;
            const std::string rest = p.substr(prefix.size());
            if (rest.empty() || rest.find('/') != std::string::npos) return;
            if (extension && *extension) {
                const size_t n = std::strlen(extension);
                if (rest.size() < n || rest.compare(rest.size() - n, n, extension) != 0) return;
            }
            names.insert(rest);
        };
        if (directories) for (const std::string& f : m->folders) collect(f);
        else for (const auto& [p, e] : m->entries) collect(p);
    }
    if (!found) return false;
    out.assign(names.begin(), names.end());
    return true;
}

FILE* open(const std::string& path, const char* mode) {
    if (!mode || mode[0] != 'r' || std::strchr(mode, '+')) return nullptr;
    std::string bytes;
    if (!read(path, bytes)) return nullptr;
    FILE* f = nullptr;
#if defined(_MSC_VER)
    if (tmpfile_s(&f) != 0) f = nullptr;
#elif defined(__ANDROID__) // no folder for temporary files that an app may write to, so tmpfile fails: one in the app's own
    static std::atomic<u32> count{0};
    const std::string temp = executableDirectory() + "/open-" + std::to_string(++count) + ".tmp";
    f = std::fopen(temp.c_str(), "w+b");
    std::remove(temp.c_str()); // stays readable until fclose
#else
    f = std::tmpfile();
#endif
    if (!f) return nullptr;
    if (!bytes.empty() && fwrite(bytes.data(), 1, bytes.size(), f) != bytes.size()) {
        fclose(f);
        return nullptr;
    }
    rewind(f);
    return f;
}

unsigned long long writeTime(const std::string& path) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    const Mounted* m = nullptr;
    return find(path, &m) ? std::max(1ull, m->time) : 0;
}

} // namespace pack
} // namespace mealkit
