-- Ember Run: a small co-op game, written only in Luau.
-- Bring embers to the fire in the middle before it goes out. Shades hunt you; a fallen friend gets up when you stand beside them.
--
-- Kick the crates at the shades to stun them.
--
-- Change this file while the game runs: saving shows it at once. The guide is docs/RULES.md in the engine's folder.
-- What is in rules.state, rules.player and rules.things is the game: every player's PC has the same values, and the engine saves,
-- replays and checks them. Everything else in this file is fixed while playing.

local rules = {}

rules.state = {
    phase = { "countdown", "playing", "won", "lost" },
    timer = 3, -- seconds left in this phase
    fire = 50, -- 0: lost, 100: won
    emberTimer = 0,
    shadeTimer = 4,
    wave = 0,
}

rules.player = { -- besides x, y, z, speed, jump, action and the others the engine fills in
    hearts = 3,
    embers = 0, -- carried
    score = 0,
    safe = 0, -- seconds without harm after a hit
    down = false,
    help = 0, -- how far a friend has helped me up
}

rules.things = {
    crate = { max = 4, size = 1, color = "#B08050", body = "box", mass = 30 }, -- body: the physics moves it
    ember = { max = 24, size = 0.4, color = "#FFB030" },
    shade = { max = 64, size = 0.9, color = "#50307A", fields = { speed = 2.5, stun = 0 } },
    fire = { max = 1, size = 1.6, color = "#FF5020" },
}

rules.hitSpeed = 3 -- hits() tells what meets at this speed (m/s) or faster

-- emit() one of these and assets/game.feedback gives it a sound and an effect
rules.events = { "Pickup", "Deliver", "Hurt", "Down", "Revive", "Kick", "Stun", "Won", "Lost" }

local ARENA = 17
local CARRY = 3 -- embers a player can hold
local HELP_TIME = 2
local KICK = 9

local function near(a, b, distance)
    local dx, dz = a.x - b.x, a.z - b.z
    return dx * dx + dz * dz < distance * distance
end

local function begin()
    state.phase = "countdown"
    state.timer = 3
    state.fire = 50
    state.emberTimer = 0
    state.shadeTimer = 4
    state.wave = 0
    for p in players() do
        p.hearts = 3
        p.embers = 0
        p.safe = 0
        p.down = false
        p.help = 0
    end
    for shade in things("shade") do remove(shade) end
    for ember in things("ember") do remove(ember) end
end

local function finish(phase, event)
    state.phase = phase
    state.timer = 5
    emit(event)
end

local function nearestStanding(shade)
    local best, bestDistance = nil, math.huge
    for p in players() do
        if p.alive and not p.down then
            local dx, dz = p.x - shade.x, p.z - shade.z
            local d = dx * dx + dz * dz
            if d < bestDistance then
                best, bestDistance = p, d
            end
        end
    end
    return best, math.sqrt(bestDistance)
end

local function hurt(p)
    p.hearts -= 1
    p.safe = 1.5
    emit("Hurt", p)
    if p.hearts <= 0 then
        p.down = true
        p.embers = 0
        p.help = 0
        emit("Down", p)
    end
end

local function stepFire(dt)
    state.fire -= (1.2 + 0.1 * state.wave) * dt
    state.emberTimer -= dt
    if state.emberTimer <= 0 then
        state.emberTimer = 1.5
        spawn("ember", { x = random(-ARENA, ARENA), z = random(-ARENA, ARENA) })
    end
end

local function stepShades(dt)
    state.shadeTimer -= dt
    if state.shadeTimer <= 0 then
        state.shadeTimer = 6
        state.wave += 1
        for i = 1, math.min(2 + state.wave, 10) do
            local angle = random(0, 2 * math.pi)
            spawn("shade", { x = math.cos(angle) * ARENA, z = math.sin(angle) * ARENA, speed = random(2, 3) + 0.1 * state.wave })
        end
    end
    for shade in things("shade") do
        if shade.stun > 0 then
            shade.stun -= dt
        else
            local prey, distance = nearestStanding(shade)
            if prey then
                if distance < 1 then
                    if prey.safe <= 0 then hurt(prey) end
                    shade.stun = 1
                else
                    shade.x += (prey.x - shade.x) / distance * shade.speed * dt
                    shade.z += (prey.z - shade.z) / distance * shade.speed * dt
                end
            end
            if shade.x * shade.x + shade.z * shade.z < 6.25 then remove(shade) end -- the fire's light
        end
    end
end

local function stepCrates()
    for p in players() do
        if p.alive and not p.down and pressed(p, "action") then
            for crate in things("crate") do
                local far = distance(p, crate)
                if far < 2 then
                    push(crate, (crate.x - p.x) / far * KICK, 3, (crate.z - p.z) / far * KICK)
                    emit("Kick", crate)
                end
            end
        end
    end
    for crate in things("crate") do
        if crate.vx * crate.vx + crate.vz * crate.vz > 9 then
            for shade in things("shade") do
                if shade.stun < 1 and near(crate, shade, 1.2) then
                    shade.stun = 3
                    emit("Stun", shade)
                end
            end
        end
        if crate.y < -5 then -- over the edge: back to the middle
            crate.x, crate.y, crate.z = random(-5, 5), 3, random(-5, 5)
            crate.vx, crate.vy, crate.vz = 0, 0, 0
        end
    end
    for _, hit in hits() do
        if kind(hit.a) == "crate" and kind(hit.b) == "crate" then emit("Kick", hit.a, hit.speed / 10) end
    end
end

local function stepPlayers(dt)
    for p in players() do
        if p.safe > 0 then p.safe -= dt end
        if p.down then
            local helped = false
            for friend in players() do
                if friend ~= p and friend.alive and not friend.down and near(friend, p, 1.5) then helped = true end
            end
            p.help = if helped then p.help + dt else 0
            if p.help >= HELP_TIME then
                p.down = false
                p.hearts = 2
                p.safe = 2
                emit("Revive", p)
            end
        elseif p.alive then
            for ember in things("ember") do
                if p.embers < CARRY and near(p, ember, 1) then
                    p.embers += 1
                    remove(ember)
                    emit("Pickup", p)
                end
            end
            if p.embers > 0 and p.x * p.x + p.z * p.z < 6.25 then
                state.fire += 4 * p.embers
                p.score += p.embers
                p.embers = 0
                emit("Deliver", p)
            end
        end
        p.speed = if p.down then 0 else 1 - 0.1 * p.embers -- embers are heavy
    end
end

function rules.start()
    spawn("fire", { x = 0, z = 0 })
    for _, place in places("Crate") do -- objects of the scene with this name
        spawn("crate", { x = place.x, y = place.y, z = place.z })
    end
    begin()
end

function rules.tick(dt)
    if state.phase ~= "playing" then
        state.timer -= dt
        if state.timer <= 0 then
            if state.phase == "countdown" then state.phase = "playing" else begin() end
        end
        return
    end
    stepFire(dt)
    stepShades(dt)
    stepCrates()
    stepPlayers(dt)

    local standing = 0
    for p in players() do
        if not p.down then standing += 1 end
    end
    if state.fire >= 100 then
        finish("won", "Won")
    elseif state.fire <= 0 or standing == 0 then
        finish("lost", "Lost")
    end
end

function rules.hud(p)
    if state.phase == "countdown" then return `Starting in {math.ceil(state.timer)}` end
    if state.phase == "won" then return "The fire burns bright. You won!" end
    if state.phase == "lost" then return "The fire went out..." end
    if p.down then return "You are down. A friend can help you up" end
    return `Fire {math.floor(state.fire)}   Hearts {p.hearts}   Embers {p.embers}/{CARRY}   Score {p.score}`
end

return rules
