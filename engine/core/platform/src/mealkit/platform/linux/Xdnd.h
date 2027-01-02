// The receiving side of XDND (the X11 drag and drop protocol, version 5): a file manager's files let go on the window. Included by Window.cpp
#pragma once

#include "mealkit/platform/UriList.h"
#include "mealkit/platform/Window.h"

#include "mealkit/core/Log.h"

#include <unistd.h>

#include <X11/Xatom.h>
#include <X11/Xlib.h>

namespace mealkit::x11 {

struct Xdnd {
    Atom aware = 0, enter = 0, position = 0, status = 0, leave = 0, drop = 0, finished = 0, selection = 0, actionCopy = 0, typeList = 0,
         uriList = 0, property = 0, incr = 0;
    ::Window source = 0;  // of the drag over the window, 0 none
    bool files = false;   // it offers a uri list
    bool waiting = false; // let go: the list was asked for
    long version = 0;
    int x = 0, y = 0; // in the window

    void init(Display* display, ::Window window) {
        const auto atom = [display](const char* name) { return XInternAtom(display, name, False); };
        aware = atom("XdndAware"), enter = atom("XdndEnter"), position = atom("XdndPosition"), status = atom("XdndStatus");
        leave = atom("XdndLeave"), drop = atom("XdndDrop"), finished = atom("XdndFinished"), selection = atom("XdndSelection");
        actionCopy = atom("XdndActionCopy"), typeList = atom("XdndTypeList"), uriList = atom("text/uri-list");
        property = atom("MEALKIT_XDND"), incr = atom("INCR");
        const long offered = 5;
        XChangeProperty(display, window, aware, XA_ATOM, 32, PropModeReplace, reinterpret_cast<const unsigned char*>(&offered), 1);
    }

    // To the source: whether the window takes it, or that it is done. Files are only ever copied
    void reply(Display* display, ::Window window, Atom type, bool accept) const {
        XEvent e{};
        e.xclient.type = ClientMessage;
        e.xclient.display = display;
        e.xclient.window = source;
        e.xclient.message_type = type;
        e.xclient.format = 32;
        e.xclient.data.l[0] = static_cast<long>(window);
        e.xclient.data.l[1] = accept ? 1 : 0;
        const Atom action = accept ? actionCopy : None;
        if (type == status) e.xclient.data.l[4] = static_cast<long>(action); // l[2], l[3] zero: send every movement
        else e.xclient.data.l[2] = static_cast<long>(action);
        XSendEvent(display, source, False, NoEventMask, &e);
        XFlush(display);
    }

    // true: the message was XDND's. dropped: gets what couldn't be asked for
    bool message(Display* display, ::Window window, const XClientMessageEvent& m, std::vector<FileDrop>& dropped) {
        if (!aware) return false;
        const auto sender = static_cast<::Window>(m.data.l[0]);
        if (m.message_type == enter) {
            source = sender;
            version = (m.data.l[1] >> 24) & 0xFF;
            waiting = false;
            files = false;
            for (int i = 2; i < 5; ++i) files = files || static_cast<Atom>(m.data.l[i]) == uriList;
            if (m.data.l[1] & 1) { // more than three types: a property of the source lists them
                Atom type = 0;
                int format = 0;
                unsigned long count = 0, after = 0;
                unsigned char* data = nullptr;
                if (XGetWindowProperty(display, source, typeList, 0, 1024, False, XA_ATOM, &type, &format, &count, &after, &data) == Success && format == 32)
                    for (unsigned long i = 0; i < count; ++i) files = files || reinterpret_cast<const Atom*>(data)[i] == uriList;
                if (data) XFree(data);
            }
        } else if (m.message_type == position) {
            if (sender != source) return true;
            const int rootX = static_cast<int>((m.data.l[2] >> 16) & 0xFFFF), rootY = static_cast<int>(m.data.l[2] & 0xFFFF);
            ::Window child = 0;
            XTranslateCoordinates(display, DefaultRootWindow(display), window, rootX, rootY, &x, &y, &child);
            reply(display, window, status, files);
        } else if (m.message_type == leave) {
            if (sender == source) source = 0;
        } else if (m.message_type == drop) {
            if (sender != source) return true;
            if (files) {
                waiting = true;
                XConvertSelection(display, selection, uriList, property, window, static_cast<Time>(m.data.l[2]));
                XFlush(display);
            } else {
                reply(display, window, finished, false);
                dropped.push_back({{}, 1, x, y});
                source = 0;
            }
        } else {
            return false;
        }
        return true;
    }

    // The source's answer to the drop
    void notify(Display* display, ::Window window, const XSelectionEvent& e, std::vector<FileDrop>& dropped) {
        if (!waiting || e.selection != selection) return;
        waiting = false;
        FileDrop out;
        out.x = x, out.y = y;
        Atom type = 0;
        int format = 0;
        unsigned long count = 0, after = 0;
        unsigned char* data = nullptr;
        const bool read = e.property != None &&
                          XGetWindowProperty(display, window, property, 0, 1 << 22, True, AnyPropertyType, &type, &format, &count, &after, &data) == Success &&
                          type != incr && format == 8 && after == 0 && data;
        if (read) {
            char host[256] = {};
            gethostname(host, sizeof(host) - 1);
            out.files = filesFromUriList({reinterpret_cast<const char*>(data), count}, host, out.unreadable);
        } else {
            out.unreadable = 1;
            MEALKIT_WARN("The dropped files' list couldn't be read");
        }
        if (data) XFree(data);
        reply(display, window, finished, !out.files.empty());
        source = 0;
        dropped.push_back(std::move(out));
    }
};

} // namespace mealkit::x11
