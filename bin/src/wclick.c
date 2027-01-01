/* wclick: list or drive controls of a window inside the Wine session,
 * without touching the Mac's mouse or keyboard.
 *
 *   wclick list    [title-substring]                 top-level windows, or one window's controls
 *   wclick listall                                   every top-level window, hidden ones too
 *   wclick press   <title-substring> <control>       BN_CLICKED sent to the parent (the reliable way)
 *   wclick click   <title-substring> <control>       posted mouse down/up (unreliable; see notes)
 *   wclick settext <title-substring> <class> <text>  WM_SETTEXT on the first visible control of that class
 *   wclick close   <title-substring>                 WM_CLOSE to the window
 *
 * By window handle (the hex number that list prints):
 *   wclick screens                         the monitors and their usable areas
 *   wclick fit       #hwnd                 move (and if needed shrink) a window so all of it is on its monitor
 *   wclick move      #hwnd <x> <y> [<w> <h>]
 *   wclick children  #hwnd                 all child windows, hidden ones too
 *   wclick gettext   #hwnd
 *   wclick text      #hwnd <text>          WM_SETTEXT on that control
 *   wclick combolist #hwnd                 items of a combo box, current one marked
 *   wclick combosel  #hwnd <index>         select an item and notify the parent (CBN_SELCHANGE)
 *   wclick lblist    #hwnd                 items of a list box, current one marked
 *   wclick lbsel     #hwnd <index>         select an item and notify the parent (LBN_SELCHANGE)
 *   wclick key       #hwnd <vk> [...]      posted WM_KEYDOWN/WM_KEYUP per virtual-key code
 *   wclick chars     #hwnd <text>          posted WM_CHAR per character
 *   wclick post|send #hwnd <msg> <wparam> <lparam>
 *
 * <control> is the control's text (line breaks and '&' are ignored when matching) or #hwnd.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char want_title[256], want_ctrl[256], want_class[128];
static HWND found_class, found_top, found_ctrl;
static int do_list, list_all, list_hidden;

/* text with line breaks and '&' removed, so "Open\nProject" matches "OpenProject" */
static void plain(const char *in, char *out, size_t n)
{
    size_t o = 0;
    for (; *in && o + 1 < n; in++)
        if (*in != '\r' && *in != '\n' && *in != '&') out[o++] = *in;
    out[o] = 0;
}

static HWND parse_hwnd(const char *s)
{
    if (*s == '#') s++;
    return (HWND)(ULONG_PTR)strtoull(s, NULL, 16);
}

static BOOL CALLBACK child_cb(HWND h, LPARAM lp)
{
    char text[256] = "", cls[128] = "", flat[256], want[256];
    RECT r;
    GetWindowTextA(h, text, sizeof(text));
    GetClassNameA(h, cls, sizeof(cls));
    GetWindowRect(h, &r);
    plain(text, flat, sizeof(flat));
    if (do_list && (list_hidden || IsWindowVisible(h)))
        printf("  %p %-28s vis=%d en=%d [%ld,%ld %ldx%ld] \"%s\"\n", (void *)h, cls, IsWindowVisible(h),
               IsWindowEnabled(h), r.left, r.top, r.right - r.left, r.bottom - r.top, flat);
    if (want_ctrl[0] && !found_ctrl && IsWindowVisible(h)) {
        plain(want_ctrl, want, sizeof(want));
        if (!lstrcmpiA(flat, want)) found_ctrl = h;
    }
    if (want_class[0] && !found_class && IsWindowVisible(h) && !lstrcmpiA(cls, want_class)) found_class = h;
    return TRUE;
}

static BOOL CALLBACK top_cb(HWND h, LPARAM lp)
{
    char text[512] = "", cls[128] = "";
    if (list_all) {
        DWORD pid = 0; RECT r;
        GetWindowThreadProcessId(h, &pid);
        GetWindowTextA(h, text, sizeof(text));
        GetClassNameA(h, cls, sizeof(cls));
        GetWindowRect(h, &r);
        printf("%p pid=%04lx vis=%d en=%d [%ld,%ld %ldx%ld] %s \"%s\"\n", (void *)h, pid, IsWindowVisible(h),
               IsWindowEnabled(h), r.left, r.top, r.right - r.left, r.bottom - r.top, cls, text);
        return TRUE;
    }
    if (!IsWindowVisible(h)) return TRUE;
    GetWindowTextA(h, text, sizeof(text));
    GetClassNameA(h, cls, sizeof(cls));
    if (do_list && !want_title[0]) printf("%p %s \"%s\"\n", (void *)h, cls, text);
    if (want_title[0] && strstr(text, want_title) && !found_top) {
        found_top = h;
        if (do_list) printf("%p %s \"%s\"\n", (void *)h, cls, text);
        EnumChildWindows(h, child_cb, 0);
    }
    return TRUE;
}

static BOOL CALLBACK mon_cb(HMONITOR mon, HDC dc, LPRECT rc, LPARAM lp)
{
    MONITORINFO mi; mi.cbSize = sizeof(mi);
    GetMonitorInfoA(mon, &mi);
    printf("monitor [%ld,%ld %ldx%ld] work [%ld,%ld %ldx%ld]%s\n",
           mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
           mi.rcWork.left, mi.rcWork.top, mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
           (mi.dwFlags & MONITORINFOF_PRIMARY) ? " primary" : "");
    return TRUE;
}

static int by_handle(int argc, char **argv)
{
    HWND h = parse_hwnd(argv[2]);
    const char *cmd = argv[1];
    if (!IsWindow(h)) { printf("no such window\n"); return 1; }

    if (!strcmp(cmd, "fit")) {
        /* move (and if needed shrink) a top-level window so all of it is on its monitor */
        MONITORINFO mi; RECT r; LONG w, x, y;
        mi.cbSize = sizeof(mi);
        GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
        GetWindowRect(h, &r);
        w = r.right - r.left;
        w = min(w, mi.rcWork.right - mi.rcWork.left);
        {
            LONG hh = min(r.bottom - r.top, mi.rcWork.bottom - mi.rcWork.top);
            x = max(mi.rcWork.left, min(r.left, mi.rcWork.right - w));
            y = max(mi.rcWork.top, min(r.top, mi.rcWork.bottom - hh));
            printf("was [%ld,%ld %ldx%ld] work [%ld,%ld %ldx%ld] -> [%ld,%ld %ldx%ld] ok=%d\n",
                   r.left, r.top, r.right - r.left, r.bottom - r.top,
                   mi.rcWork.left, mi.rcWork.top, mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
                   x, y, w, hh, SetWindowPos((HWND)parse_hwnd(argv[2]), 0, x, y, w, hh, SWP_NOZORDER | SWP_NOACTIVATE));
        }
        return 0;
    }
    if (!strcmp(cmd, "move") && argc > 4) {
        RECT r; HWND win = parse_hwnd(argv[2]);
        GetWindowRect(win, &r);
        printf("ok=%d\n", SetWindowPos(win, 0, atoi(argv[3]), atoi(argv[4]),
               argc > 6 ? atoi(argv[5]) : r.right - r.left, argc > 6 ? atoi(argv[6]) : r.bottom - r.top,
               SWP_NOZORDER | SWP_NOACTIVATE));
        return 0;
    }
    if (!strcmp(cmd, "children")) {
        do_list = 1; list_hidden = 1;
        EnumChildWindows(h, child_cb, 0);
        return 0;
    }
    if (!strcmp(cmd, "gettext")) {
        char buf[4096] = "";
        SendMessageA(h, WM_GETTEXT, sizeof(buf), (LPARAM)buf);
        printf("%s\n", buf);
        return 0;
    }
    if (!strcmp(cmd, "text") && argc > 3) {
        SendMessageA(h, WM_SETTEXT, 0, (LPARAM)argv[3]);
        printf("set %p\n", (void *)h);
        return 0;
    }
    if (!strcmp(cmd, "combolist")) {
        LRESULT n = SendMessageA(h, CB_GETCOUNT, 0, 0), cur = SendMessageA(h, CB_GETCURSEL, 0, 0), i;
        printf("count=%ld cursel=%ld\n", (long)n, (long)cur);
        for (i = 0; i < n; i++) {
            char buf[1024] = "";
            if (SendMessageA(h, CB_GETLBTEXTLEN, i, 0) < (LRESULT)sizeof(buf))
                SendMessageA(h, CB_GETLBTEXT, i, (LPARAM)buf);
            printf("%c%3ld %s\n", i == cur ? '*' : ' ', (long)i, buf);
        }
        return 0;
    }
    if (!strcmp(cmd, "combosel") && argc > 3) {
        int idx = atoi(argv[3]);
        if (SendMessageA(h, CB_SETCURSEL, idx, 0) == CB_ERR) { printf("no such item\n"); return 1; }
        SendMessageA(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), CBN_SELCHANGE), (LPARAM)h);
        printf("selected %d\n", idx);
        return 0;
    }
    if (!strcmp(cmd, "lblist")) {
        LRESULT n = SendMessageA(h, LB_GETCOUNT, 0, 0), cur = SendMessageA(h, LB_GETCURSEL, 0, 0), i;
        printf("count=%ld cursel=%ld\n", (long)n, (long)cur);
        for (i = 0; i < n; i++) {
            char buf[1024] = "";
            if (SendMessageA(h, LB_GETTEXTLEN, i, 0) < (LRESULT)sizeof(buf))
                SendMessageA(h, LB_GETTEXT, i, (LPARAM)buf);
            printf("%c%3ld data=%lld %s\n", i == cur ? '*' : ' ', (long)i,
                   (long long)SendMessageA(h, LB_GETITEMDATA, i, 0), buf);
        }
        return 0;
    }
    if (!strcmp(cmd, "lbsel") && argc > 3) {
        int idx = atoi(argv[3]);
        if (SendMessageA(h, LB_SETCURSEL, idx, 0) == LB_ERR) { printf("no such item\n"); return 1; }
        SendMessageA(GetParent(h), WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(h), LBN_SELCHANGE), (LPARAM)h);
        printf("selected %d\n", idx);
        return 0;
    }
    if (!strcmp(cmd, "key")) {
        int i;
        for (i = 3; i < argc; i++) {
            UINT vk = (UINT)strtoul(argv[i], NULL, 0), sc = MapVirtualKeyA(vk, 0);
            PostMessageA(h, WM_KEYDOWN, vk, 1 | (sc << 16));
            PostMessageA(h, WM_KEYUP, vk, 1 | (sc << 16) | 0xC0000000);
        }
        printf("keys posted\n");
        return 0;
    }
    if (!strcmp(cmd, "chars") && argc > 3) {
        const char *p;
        for (p = argv[3]; *p; p++) PostMessageA(h, WM_CHAR, (unsigned char)*p, 1);
        printf("chars posted\n");
        return 0;
    }
    if ((!strcmp(cmd, "post") || !strcmp(cmd, "send")) && argc > 5) {
        UINT msg = (UINT)strtoul(argv[3], NULL, 0);
        WPARAM wp = (WPARAM)strtoull(argv[4], NULL, 0);
        LPARAM lp = (LPARAM)strtoll(argv[5], NULL, 0);
        if (!strcmp(cmd, "post")) printf("posted %d\n", PostMessageA(h, msg, wp, lp));
        else printf("result %lld\n", (long long)SendMessageA(h, msg, wp, lp));
        return 0;
    }
    printf("bad arguments\n");
    return 2;
}

int main(int argc, char **argv)
{
    static const char *handle_cmds[] = { "children", "fit", "move", "gettext", "text", "combolist", "combosel", "lblist", "lbsel", "key", "chars", "post", "send" };
    size_t i;
    if (argc < 2) return 2;
    for (i = 0; i < sizeof(handle_cmds) / sizeof(handle_cmds[0]); i++)
        if (!strcmp(argv[1], handle_cmds[i])) return argc > 2 ? by_handle(argc, argv) : 2;

    do_list = !strcmp(argv[1], "list");
    if (!strcmp(argv[1], "listall")) { list_all = 1; EnumWindows(top_cb, 0); return 0; }
    if (!strcmp(argv[1], "screens")) { EnumDisplayMonitors(NULL, NULL, mon_cb, 0); return 0; }
    if (argc > 2) lstrcpynA(want_title, argv[2], sizeof(want_title));
    if (!strcmp(argv[1], "settext")) { if (argc > 3) lstrcpynA(want_class, argv[3], sizeof(want_class)); }
    else if (argc > 3 && argv[3][0] != '#') lstrcpynA(want_ctrl, argv[3], sizeof(want_ctrl));
    EnumWindows(top_cb, 0);
    if (do_list) return 0;
    if (!found_top) { printf("window not found\n"); return 1; }
    if (!strcmp(argv[1], "close")) {
        PostMessageA(found_top, WM_CLOSE, 0, 0);
        printf("closed %p\n", (void *)found_top);
        return 0;
    }
    if (!strcmp(argv[1], "settext")) {
        if (!found_class || argc < 5) { printf("control not found\n"); return 1; }
        SendMessageA(found_class, WM_SETTEXT, 0, (LPARAM)argv[4]);
        printf("set %p\n", (void *)found_class);
        return 0;
    }
    if (argc > 3 && argv[3][0] == '#') found_ctrl = parse_hwnd(argv[3]);
    if (!found_ctrl || !IsWindow(found_ctrl)) { printf("control not found\n"); return 1; }
    if (!IsWindowEnabled(found_ctrl)) { printf("control is disabled\n"); return 1; }
    if (!strcmp(argv[1], "press")) {
        /* Tell the parent the button was clicked. Posted mouse messages and BM_CLICK
         * did nothing on the Flasher's Delphi buttons, and its Read button then
         * ignored everything until the app was restarted. */
        PostMessageA(GetParent(found_ctrl), WM_COMMAND,
                     MAKEWPARAM(GetDlgCtrlID(found_ctrl), BN_CLICKED), (LPARAM)found_ctrl);
        printf("pressed %p\n", (void *)found_ctrl);
        return 0;
    }
    {
        RECT r; LPARAM pos;
        GetClientRect(found_ctrl, &r);
        pos = MAKELPARAM((r.right) / 2, (r.bottom) / 2);
        PostMessageA(found_ctrl, WM_LBUTTONDOWN, MK_LBUTTON, pos);
        PostMessageA(found_ctrl, WM_LBUTTONUP, 0, pos);
        printf("clicked %p\n", (void *)found_ctrl);
    }
    return 0;
}
