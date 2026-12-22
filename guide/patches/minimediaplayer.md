# minimediaplayer (music selection)
CONFIRMED in code. Only a hud.xex opens it, with XamAppLoad("minimediaplayer.xex", user, ..): without parameters (hud9199 913F3474, hud17559 913F1994)
or with one word, 1 (913E62D0 / 913E57D8). No overlapped, no result. Program id 15 in both. `Same` is right, no translation.

17559's page is the same program compiled again: the same 84 imports (XamAlloc apart), 22 messages to application 0xFA with equal numbers and sizes, enumerators of
5344, 5672, 20 and 12 byte items, UpnpAVServerSearch* with equal arguments, notifications 0x8A000004 and 0x0A000001, XUI messages received equal.
XNotify listeners are made with version 5 instead of 10: fine, both ids have version 0.
Different: XM_GET_CURSEL (patch.py). Its class names are not registered by xam 17559.
Close: XMsgCancelIORequest(.., wait) for its media requests, as 17559's page does. xam closes it when a title starts (81912F78 / 816BDDA4), by the name of
the program: the plugin keeps the name, so that still works.
