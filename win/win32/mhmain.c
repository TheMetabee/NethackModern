/* $NHDT-Header: NetHack 5.0 mhmain.c 2026/06/20_22:26:43 NetHack-5.0:1.103 $ */
/* Copyright (C) 2001 by Alex Kompel  */
/* NetHack may be freely redistributed.  See license for details. */

#include "winMS.h"
#include <commdlg.h>
#include "config.h"
#if !defined(PATCHLEVEL_H)
#include "patchlevel.h"
#endif
#include "resource.h"
#include "mhmsg.h"
#include "mhinput.h"
#include "mhmain.h"
#include "mhmenu.h"
#include "mhstatus.h"
#include "mhmsgwnd.h"
#include "mhmap.h"
#include "mhtheme.h"
#include "mhfont.h"
#include "mhsplash.h"
#include "mhcharsel.h"
#include "mhend.h"
#include "fxview.h" /* NetHack Modern: Help > Check for updates */

typedef struct mswin_nethack_main_window {
    int mapAcsiiModeSave;
} NHMainWindow, *PNHMainWindow;

extern winid WIN_STATUS;

static TCHAR szMainWindowClass[] = TEXT("MSNHMainWndClass");
static TCHAR szTitle[MAX_LOADSTRING];
struct window_tracking_data windowdata[MAXWINDOWS];
extern void mswin_display_splash_window(BOOL);
extern void free_menu_data(void); /* mhmenu.c */
LRESULT CALLBACK MainWndProc(HWND, UINT, WPARAM, LPARAM);
LRESULT CALLBACK About(HWND, UINT, WPARAM, LPARAM);
static LRESULT onWMCommand(HWND hWnd, WPARAM wParam, LPARAM lParam);
static void onMSNHCommand(HWND hWnd, WPARAM wParam, LPARAM lParam);
static void register_main_window_class(void);
static int menuid2mapmode(int menuid);
static int mapmode2menuid(int map_mode);
static void nhlock_windows(BOOL lock);
static char *nh_compose_ascii_screenshot(void);
#ifdef ENHANCED_SYMBOLS
static WCHAR *nh_compose_unicode_screenshot(void);
#endif
static void mswin_apply_window_style_all(void);
// returns strdup() created pointer - callee assumes the ownership

HWND
mswin_init_main_window(void)
{
    static int run_once = 0;
    HWND ret;
    WINDOWPLACEMENT wp;

    /* register window class */
    if (!run_once) {
        LoadString(GetNHApp()->hApp, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
        register_main_window_class();
        run_once = 1;
    }

    /* create the main window */
    ret =
        CreateWindow(szMainWindowClass, /* registered class name */
                     szTitle,           /* window name */
                     WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, /* window style */
                     CW_USEDEFAULT,    /* horizontal position of window */
                     CW_USEDEFAULT,    /* vertical position of window */
                     CW_USEDEFAULT,    /* window width */
                     CW_USEDEFAULT,    /* window height */
                     NULL,             /* handle to parent or owner window */
                     NULL,             /* menu handle or child identifier */
                     GetNHApp()->hApp, /* handle to application instance */
                     NULL              /* window-creation data */
                     );

    if (!ret)
        panic("Cannot create main window");

    if (GetNHApp()->regMainMinX != CW_USEDEFAULT) {
        wp.length = sizeof(wp);
        wp.showCmd = GetNHApp()->regMainShowState;

        wp.ptMinPosition.x = GetNHApp()->regMainMinX;
        wp.ptMinPosition.y = GetNHApp()->regMainMinY;

        wp.ptMaxPosition.x = GetNHApp()->regMainMaxX;
        wp.ptMaxPosition.y = GetNHApp()->regMainMaxY;

        wp.rcNormalPosition.left = GetNHApp()->regMainLeft;
        wp.rcNormalPosition.top = GetNHApp()->regMainTop;
        wp.rcNormalPosition.right = GetNHApp()->regMainRight;
        wp.rcNormalPosition.bottom = GetNHApp()->regMainBottom;
        SetWindowPlacement(ret, &wp);
    } else
        ShowWindow(ret, SW_SHOWDEFAULT);

    UpdateWindow(ret);
    return ret;
}

void
register_main_window_class(void)
{
    WNDCLASS wcex;

    ZeroMemory(&wcex, sizeof(wcex));
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = (WNDPROC) MainWndProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = 0;
    wcex.hInstance = GetNHApp()->hApp;
    wcex.hIcon = LoadIcon(GetNHApp()->hApp, (LPCTSTR) IDI_NETHACKW);
    wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
    wcex.hbrBackground = CreateSolidBrush(TH_BG_APP); /* NetHack Modern */
    wcex.lpszMenuName = (TCHAR *) IDC_NETHACKW;
    wcex.lpszClassName = szMainWindowClass;

    RegisterClass(&wcex);
}

/*
 * Keypad keys are translated to the normal values below.
 * Shifted keypad keys are translated to the
 *    shift values below.
 */

enum KEY_INDEXES {
    KEY_NW,
    KEY_N,
    KEY_NE,
    KEY_MINUS,
    KEY_W,
    KEY_GOINTERESTING,
    KEY_E,
    KEY_PLUS,
    KEY_SW,
    KEY_S,
    KEY_SE,
    KEY_INV,
    KEY_WAITLOOK,
    KEY_LAST
};

static const unsigned char
    /* normal, shift, control */
    keypad[KEY_LAST][3] =
        {
          { 'y', 'Y', C('y') },    /* 7 */
          { 'k', 'K', C('k') },    /* 8 */
          { 'u', 'U', C('u') },    /* 9 */
          { 'm', C('p'), C('p') }, /* - */
          { 'h', 'H', C('h') },    /* 4 */
          { 'g', 'G', 'g' },       /* 5 */
          { 'l', 'L', C('l') },    /* 6 */
          { '+', 'P', C('p') },    /* + */
          { 'b', 'B', C('b') },    /* 1 */
          { 'j', 'J', C('j') },    /* 2 */
          { 'n', 'N', C('n') },    /* 3 */
          { 'i', 'I', C('i') },    /* Ins */
          { '.', ':', ':' }        /* Del */
        },
    numpad[KEY_LAST][3] = {
        { '7', M('7'), '7' },    /* 7 */
        { '8', M('8'), '8' },    /* 8 */
        { '9', M('9'), '9' },    /* 9 */
        { 'm', C('p'), C('p') }, /* - */
        { '4', M('4'), '4' },    /* 4 */
        { '5', M('5'), '5' },    /* 5 */
        { '6', M('6'), '6' },    /* 6 */
        { '+', 'P', C('p') },    /* + */
        { '1', M('1'), '1' },    /* 1 */
        { '2', M('2'), '2' },    /* 2 */
        { '3', M('3'), '3' },    /* 3 */
        { '0', M('0'), '0' },    /* Ins */
        { '.', ':', ':' }        /* Del */
    };

#define STATEON(x) ((GetKeyState(x) & 0xFFFE) != 0)
#define KEYTABLE_REGULAR(x) ((iflags.num_pad ? numpad : keypad)[x][0])
#define KEYTABLE_SHIFT(x) ((iflags.num_pad ? numpad : keypad)[x][1])
#define KEYTABLE(x) \
    (STATEON(VK_SHIFT) ? KEYTABLE_SHIFT(x) : KEYTABLE_REGULAR(x))

static const char *extendedlist = "acdefijlmnopqrstuvw?2";

#define SCANLO 0x02
static const char scanmap[] = {
    /* ... */
    '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 0, 0, 0, 0, 'q', 'w',
    'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n', 0, 'a', 's', 'd',
    'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\', 'z', 'x', 'c', 'v',
    'b', 'n', 'm', ',', '.', '?' /* ... */
};

#define IDT_FUZZ_TIMER 100

/*
//  FUNCTION: WndProc(HWND, unsigned, WORD, LONG)
//
//  PURPOSE:  Processes messages for the main window.
*/
LRESULT CALLBACK
MainWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    PNHMainWindow data = (PNHMainWindow) GetWindowLongPtr(hWnd, GWLP_USERDATA);

    switch (message) {
    case WM_CREATE:
        /* set window data */
        data = (PNHMainWindow) malloc(sizeof(NHMainWindow));
        if (!data)
            panic("out of memory");

        ZeroMemory(data, sizeof(NHMainWindow));
        data->mapAcsiiModeSave = MAP_MODE_ASCII12x16;
        SetWindowLongPtr(hWnd, GWLP_USERDATA, (LONG_PTR) data);
        windowdata[NHW_MAIN].address = (genericptr_t) data;

        /* update menu items */
        CheckMenuItem(
            GetMenu(hWnd), IDM_SETTING_LOCKWINDOWS,
            MF_BYCOMMAND
                | (GetNHApp()->bWindowsLocked ? MF_CHECKED : MF_UNCHECKED));

        CheckMenuItem(GetMenu(hWnd), IDM_SETTING_AUTOLAYOUT,
                      GetNHApp()->bAutoLayout ? MF_CHECKED : MF_UNCHECKED);

        /* store handle to the mane menu in the application record */
        GetNHApp()->hMainWnd = hWnd;
        break;

    case WM_MSNH_COMMAND:
        onMSNHCommand(hWnd, wParam, lParam);
        break;

    case WM_KEYDOWN: {

        /* NetHack Modern: Ctrl+= / Ctrl+- zoom the map, Ctrl+0 resets */
        if (STATEON(VK_CONTROL) && iflags.fx_theme) {
            if (wParam == VK_OEM_PLUS || wParam == VK_ADD) {
                mswin_map_zoom(1);
                return 0;
            }
            if (wParam == VK_OEM_MINUS || wParam == VK_SUBTRACT) {
                mswin_map_zoom(-1);
                return 0;
            }
            if (wParam == '0' || wParam == VK_NUMPAD0) {
                mswin_map_zoom(0);
                return 0;
            }
        }

        /* translate arrow keys into nethack commands */
        switch (wParam) {
        case VK_LEFT:
            if (STATEON(VK_CONTROL)) {
                /* scroll map window one line left */
                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_HSCROLL,
                            MAKEWPARAM(SB_LINEUP, 0), (LPARAM) NULL);
            } else {
                NHEVENT_KBD(KEYTABLE(KEY_W));
            }
            return 0;

        case VK_RIGHT:
            if (STATEON(VK_CONTROL)) {
                /* scroll map window one line right */
                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_HSCROLL,
                            MAKEWPARAM(SB_LINEDOWN, 0), (LPARAM) NULL);
            } else {
                NHEVENT_KBD(KEYTABLE(KEY_E));
            }
            return 0;

        case VK_UP:
            if (STATEON(VK_CONTROL)) {
                /* scroll map window one line up */
                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_VSCROLL,
                            MAKEWPARAM(SB_LINEUP, 0), (LPARAM) NULL);
            } else {
                NHEVENT_KBD(KEYTABLE(KEY_N));
            }
            return 0;

        case VK_DOWN:
            if (STATEON(VK_CONTROL)) {
                /* scroll map window one line down */
                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_VSCROLL,
                            MAKEWPARAM(SB_LINEDOWN, 0), (LPARAM) NULL);
            } else {
                NHEVENT_KBD(KEYTABLE(KEY_S));
            }
            return 0;

        case VK_HOME:
            if (STATEON(VK_CONTROL)) {
                /* scroll map window to upper left corner */
                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_VSCROLL,
                            MAKEWPARAM(SB_THUMBTRACK, 0), (LPARAM) NULL);

                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_HSCROLL,
                            MAKEWPARAM(SB_THUMBTRACK, 0), (LPARAM) NULL);
            } else {
                NHEVENT_KBD(KEYTABLE(KEY_NW));
            }
            return 0;

        case VK_END:
            if (STATEON(VK_CONTROL)) {
                /* scroll map window to lower right corner */
                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_VSCROLL,
                            MAKEWPARAM(SB_THUMBTRACK, ROWNO), (LPARAM) NULL);

                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_HSCROLL,
                            MAKEWPARAM(SB_THUMBTRACK, COLNO), (LPARAM) NULL);
            } else {
                NHEVENT_KBD(KEYTABLE(KEY_SW));
            }
            return 0;

        case VK_PRIOR:
            if (STATEON(VK_CONTROL)) {
                /* scroll map window one page up */
                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_VSCROLL,
                            MAKEWPARAM(SB_PAGEUP, 0), (LPARAM) NULL);
            } else {
                NHEVENT_KBD(KEYTABLE(KEY_NE));
            }
            return 0;

        case VK_NEXT:
            if (STATEON(VK_CONTROL)) {
                /* scroll map window one page down */
                SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_VSCROLL,
                            MAKEWPARAM(SB_PAGEDOWN, 0), (LPARAM) NULL);
            } else {
                NHEVENT_KBD(KEYTABLE(KEY_SE));
            }
            return 0;

        case VK_DECIMAL:
        case VK_DELETE:
            NHEVENT_KBD(KEYTABLE(KEY_WAITLOOK));
            return 0;

        case VK_INSERT:
            NHEVENT_KBD(KEYTABLE(KEY_INV));
            return 0;

        case VK_SUBTRACT:
            NHEVENT_KBD(KEYTABLE(KEY_MINUS));
            return 0;

        case VK_ADD:
            NHEVENT_KBD(KEYTABLE(KEY_PLUS));
            return 0;

#if defined(DEBUG) && defined(_MSC_VER)
        case VK_PAUSE:
            if (IsDebuggerPresent()) {
                iflags.debug_fuzzer = !iflags.debug_fuzzer;
                return 0;
            }
            break;
#endif

        case VK_CLEAR: /* This is the '5' key */
            NHEVENT_KBD(KEYTABLE(KEY_GOINTERESTING));
            return 0;

        case VK_F4:
            if (IS_MAP_FIT_TO_SCREEN(iflags.wc_map_mode)) {
                mswin_select_map_mode(IS_MAP_ASCII(iflags.wc_map_mode)
                                          ? data->mapAcsiiModeSave
                                          : MAP_MODE_TILES);
            } else {
                mswin_select_map_mode(IS_MAP_ASCII(iflags.wc_map_mode)
                                          ? MAP_MODE_ASCII_FIT_TO_SCREEN
                                          : MAP_MODE_TILES_FIT_TO_SCREEN);
            }
            return 0;

        case VK_F5:
            if (IS_MAP_ASCII(iflags.wc_map_mode)) {
                if (IS_MAP_FIT_TO_SCREEN(iflags.wc_map_mode)) {
                    mswin_select_map_mode(MAP_MODE_TILES_FIT_TO_SCREEN);
                } else {
                    mswin_select_map_mode(MAP_MODE_TILES);
                }
            } else {
                if (IS_MAP_FIT_TO_SCREEN(iflags.wc_map_mode)) {
                    mswin_select_map_mode(MAP_MODE_ASCII_FIT_TO_SCREEN);
                } else {
                    mswin_select_map_mode(data->mapAcsiiModeSave);
                }
            }
            return 0;

        default: {
            WORD c;
            BYTE kbd_state[256];

            c = 0;
            ZeroMemory(kbd_state, sizeof(kbd_state));
            (void) GetKeyboardState(kbd_state);

            if (ToAscii((UINT) wParam, (lParam >> 16) & 0xFF, kbd_state, &c, 0)) {
                NHEVENT_KBD(c & 0xFF);
                return 0;
            } else {
                return 1;
            }
        }

        } /* end switch */
    } break;

    case WM_MOUSEWHEEL:
        /* NetHack Modern: Ctrl+wheel zooms the map */
        if ((GET_KEYSTATE_WPARAM(wParam) & MK_CONTROL) && iflags.fx_theme) {
            mswin_map_zoom(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1);
            return 0;
        }
        return DefWindowProc(hWnd, message, wParam, lParam);

    case WM_SYSCHAR: /* Alt-char pressed */
    {
        /*
          If not nethackmode, don't handle Alt-keys here.
          If no Alt-key pressed it can never be an extended command
        */
        if (GetNHApp()->regNetHackMode && ((lParam & 1 << 29) != 0)) {
            unsigned char c = (unsigned char) (wParam & 0xFF);
            unsigned char scancode = (lParam >> 16) & 0xFF;
            if (strchr(extendedlist, tolower(c)) != 0) {
                NHEVENT_KBD(M(tolower(c)));
            } else if (scancode == (SCANLO + SIZE(scanmap)) - 1) {
                NHEVENT_KBD(M('?'));
            }
            return 0;
        }
        return DefWindowProc(hWnd, message, wParam, lParam);
    } break;

    case WM_COMMAND:
        /* process commands - menu commands mostly */
        if (onWMCommand(hWnd, wParam, lParam))
            return DefWindowProc(hWnd, message, wParam, lParam);
        else
            return 0;

    case WM_MOVE:
    case WM_SIZE: {
        WINDOWPLACEMENT wp;

        mswin_layout_main_window(NULL);
        mswin_menu_screen_place(hWnd); /* NetHack Modern: title screen */
        mswin_char_screen_place(hWnd); /* ... and name, character */
        mswin_end_screen_place(hWnd);  /* ... and death, scores */

        wp.length = sizeof(wp);
        if (GetWindowPlacement(hWnd, &wp)) {
            GetNHApp()->regMainShowState =
                (wp.showCmd == SW_SHOWMAXIMIZED ? SW_SHOWMAXIMIZED
                                                : SW_SHOWNORMAL);

            GetNHApp()->regMainMinX = wp.ptMinPosition.x;
            GetNHApp()->regMainMinY = wp.ptMinPosition.y;

            GetNHApp()->regMainMaxX = wp.ptMaxPosition.x;
            GetNHApp()->regMainMaxY = wp.ptMaxPosition.y;

            GetNHApp()->regMainLeft = wp.rcNormalPosition.left;
            GetNHApp()->regMainTop = wp.rcNormalPosition.top;
            GetNHApp()->regMainRight = wp.rcNormalPosition.right;
            GetNHApp()->regMainBottom = wp.rcNormalPosition.bottom;
        }
        break;
    }
    case WM_SETFOCUS:
        /* if there is a menu window out there -
           transfer input focus to it */
        if (IsWindow(GetNHApp()->hPopupWnd)) {
            SetFocus(GetNHApp()->hPopupWnd);
        }
        break;

    case WM_CLOSE: {
        /* exit gracefully */
        /* NetHack Modern: closing the window ends the program rather than
           going back to the title screen (unless the close is cancelled) */
        boolean again = mswin_play_again;

        mswin_play_again = FALSE;
        if (program_state.gameover) {
            /* assume the user really meant this, as the game is already
             * over... */
            /* to make sure we still save bones, just set stop printing flag
             */
            program_state.stopprint++;
            NHEVENT_KBD(
                '\033'); /* and send keyboard input as if user pressed ESC */
            /* additional code for this is done in menu and rip windows */
        } else if (!program_state.something_worth_saving) {
            /* User exited before the game started, e.g. during splash display
             */
            /* Just get out. */
            bail((char *) 0);
        } else {
            /* prompt user for action */
            switch (NHMessageBox(hWnd, TEXT("Save?"),
                                 MB_YESNOCANCEL | MB_ICONQUESTION)) {
            case IDYES:
#ifdef SAFERHANGUP
                /* destroy popup window - it has its own loop and we need to
                return control to NetHack core at this point */
                if (IsWindow(GetNHApp()->hPopupWnd))
                    SendMessage(GetNHApp()->hPopupWnd, WM_COMMAND, IDCANCEL,
                                0);

                /* tell NetHack core that "hangup" is requested */
                hangup(1);
#else
                NHEVENT_KBD('y');
                dosave();
#endif
                break;
            case IDNO:
                NHEVENT_KBD('q');
                done(QUIT);
                break;
            case IDCANCEL:
                mswin_play_again = again;
                break;
            }
        }
    }
        return 0;

    case WM_DESTROY:
        /* apparently we never get here
           TODO: work on exit routines - need to send
           WM_QUIT somehow */

        /* clean up */
        free((PNHMainWindow) GetWindowLongPtr(hWnd, GWLP_USERDATA));
        SetWindowLongPtr(hWnd, GWLP_USERDATA, (LONG_PTR) 0);
        windowdata[NHW_MAIN].address = 0;
        // PostQuitMessage(0);
        exit(1);
        break;

    case WM_DPICHANGED: {
        mswin_layout_main_window(NULL);
    } break;

    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

void
onMSNHCommand(HWND hWnd, WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(hWnd);
    UNREFERENCED_PARAMETER(wParam);
    UNREFERENCED_PARAMETER(lParam);

    switch (wParam) {
    /* new window was just added */
    case MSNH_MSG_ADDWND: {
        PMSNHMsgAddWnd msg_param = (PMSNHMsgAddWnd) lParam;
        HWND child;

        if (GetNHApp()->windowlist[msg_param->wid].type == NHW_MAP)
            mswin_select_map_mode(iflags.wc_map_mode);

        child = GetNHApp()->windowlist[msg_param->wid].win;
        nhUse(child);
    } break;

    case MSNH_MSG_RANDOM_INPUT: {
        nhassert(iflags.debug_fuzzer);
        NHEVENT_KBD(randomkey());
    } break;

    }
}

/* adjust windows to fit main window layout
   ---------------------------
   |        Status           |
   +-------------------------+
   |                         |
   |                         |
   |          MAP            |
   |                         |
   |                         |
   +-------------------------+
   |       Messages          |
   ---------------------------
*/
void
mswin_layout_main_window(HWND changed_child)
{
    winid i;
    RECT client_rt, wnd_rect;
    POINT status_org;
    SIZE status_size;
    POINT msg_org;
    SIZE msg_size;
    POINT map_org;
    SIZE map_size;
    SIZE menu_size;
    HWND wnd_status, wnd_msg;
    PNHMainWindow data;

    if (GetNHApp()->bAutoLayout) {
        GetClientRect(GetNHApp()->hMainWnd, &client_rt);
        data = (PNHMainWindow) GetWindowLongPtr(GetNHApp()->hMainWnd,
                                                GWLP_USERDATA);

        /* get sizes of child windows */
        wnd_status = mswin_hwnd_from_winid(WIN_STATUS);
        if (IsWindow(wnd_status)) {
            mswin_status_window_size(wnd_status, &status_size);
        } else {
            status_size.cx = status_size.cy = 0;
        }

        wnd_msg = mswin_hwnd_from_winid(WIN_MESSAGE);
        if (IsWindow(wnd_msg) && !(iflags.fx_theme && iflags.fx_msg_overlay)) {
            mswin_message_window_size(wnd_msg, &msg_size);
        } else {
            /* (NetHack Modern: messages float on the map instead) */
            msg_size.cx = msg_size.cy = 0;
        }

        /* find all menu windows and calculate the size */
        menu_size.cx = menu_size.cy = 0;
        for (i = 0; i < MAXWINDOWS; i++) {
            SIZE tmp_size;
            if (GetNHApp()->windowlist[i].win
                && !GetNHApp()->windowlist[i].dead
                && GetNHApp()->windowlist[i].type == NHW_MENU) {
                mswin_menu_window_size(GetNHApp()->windowlist[i].win,
                                       &tmp_size);
                menu_size.cx = max(menu_size.cx, tmp_size.cx);
                menu_size.cy = max(menu_size.cy, tmp_size.cy);
            }
        }

        /* set window positions */
        SetRect(&wnd_rect, client_rt.left, client_rt.top, client_rt.right,
                client_rt.bottom);
        if (mswin_topbar_height() > 0) { /* NetHack Modern: topic bar */
            mswin_topbar_place(client_rt.right);
            wnd_rect.top += mswin_topbar_height();
        }
        switch (iflags.wc_align_status) {
        case ALIGN_LEFT:
            status_size.cx = (wnd_rect.right - wnd_rect.left) / 4;
            status_size.cy =
                (wnd_rect.bottom - wnd_rect.top); // that won't look good
            status_org.x = wnd_rect.left;
            status_org.y = wnd_rect.top;
            wnd_rect.left += status_size.cx;
            break;

        case ALIGN_RIGHT:
            status_size.cx = (wnd_rect.right - wnd_rect.left) / 4;
            status_size.cy =
                (wnd_rect.bottom - wnd_rect.top); // that won't look good
            status_org.x = wnd_rect.right - status_size.cx;
            status_org.y = wnd_rect.top;
            wnd_rect.right -= status_size.cx;
            break;

        case ALIGN_TOP:
            status_size.cx = (wnd_rect.right - wnd_rect.left);
            status_org.x = wnd_rect.left;
            status_org.y = wnd_rect.top;
            wnd_rect.top += status_size.cy;
            break;

        case ALIGN_BOTTOM:
        default:
            status_size.cx = (wnd_rect.right - wnd_rect.left);
            status_org.x = wnd_rect.left;
            status_org.y = wnd_rect.bottom - status_size.cy;
            wnd_rect.bottom -= status_size.cy;
            break;
        }

        switch (iflags.wc_align_message) {
        case ALIGN_LEFT:
            msg_size.cx = (wnd_rect.right - wnd_rect.left) / 4;
            msg_size.cy = (wnd_rect.bottom - wnd_rect.top);
            msg_org.x = wnd_rect.left;
            msg_org.y = wnd_rect.top;
            wnd_rect.left += msg_size.cx;
            break;

        case ALIGN_RIGHT:
            msg_size.cx = (wnd_rect.right - wnd_rect.left) / 4;
            msg_size.cy = (wnd_rect.bottom - wnd_rect.top);
            msg_org.x = wnd_rect.right - msg_size.cx;
            msg_org.y = wnd_rect.top;
            wnd_rect.right -= msg_size.cx;
            break;

        case ALIGN_TOP:
            msg_size.cx = (wnd_rect.right - wnd_rect.left);
            msg_org.x = wnd_rect.left;
            msg_org.y = wnd_rect.top;
            wnd_rect.top += msg_size.cy;
            break;

        case ALIGN_BOTTOM:
        default:
            msg_size.cx = (wnd_rect.right - wnd_rect.left);
            msg_org.x = wnd_rect.left;
            msg_org.y = wnd_rect.bottom - msg_size.cy;
            wnd_rect.bottom -= msg_size.cy;
            break;
        }

        /* map window */
        map_org.x = wnd_rect.left;
        map_org.y = wnd_rect.top;
        map_size.cx = wnd_rect.right - wnd_rect.left;
        map_size.cy = wnd_rect.bottom - wnd_rect.top;

        GetNHApp()->rtStatusWindow.left = status_org.x;
        GetNHApp()->rtStatusWindow.top = status_org.y;
        GetNHApp()->rtStatusWindow.right = status_org.x + status_size.cx;
        GetNHApp()->rtStatusWindow.bottom = status_org.y + status_size.cy;

        GetNHApp()->rtTextWindow.left = map_org.x;
        GetNHApp()->rtTextWindow.top = map_org.y;
        GetNHApp()->rtTextWindow.right =
            map_org.x + (wnd_rect.right - wnd_rect.left);
        GetNHApp()->rtTextWindow.bottom = map_org.y + map_size.cy;

        GetNHApp()->rtMapWindow.left = map_org.x;
        GetNHApp()->rtMapWindow.top = map_org.y;
        GetNHApp()->rtMapWindow.right = map_org.x + map_size.cx;
        GetNHApp()->rtMapWindow.bottom = map_org.y + map_size.cy;

        GetNHApp()->rtMsgWindow.left = msg_org.x;
        GetNHApp()->rtMsgWindow.top = msg_org.y;
        GetNHApp()->rtMsgWindow.right = msg_org.x + msg_size.cx;
        GetNHApp()->rtMsgWindow.bottom = msg_org.y + msg_size.cy;

        /*  map_width/4 < menu_width < map_width*2/3 */
        GetNHApp()->rtMenuWindow.left =
            GetNHApp()->rtMapWindow.right
            - min(map_size.cx * 2 / 3, max(map_size.cx / 4, menu_size.cx));
        GetNHApp()->rtMenuWindow.top = GetNHApp()->rtMapWindow.top;
        GetNHApp()->rtMenuWindow.right = GetNHApp()->rtMapWindow.right;
        GetNHApp()->rtMenuWindow.bottom = GetNHApp()->rtMapWindow.bottom;

        GetNHApp()->rtInvenWindow.left = GetNHApp()->rtMenuWindow.left;
        GetNHApp()->rtInvenWindow.top = GetNHApp()->rtMenuWindow.top;
        GetNHApp()->rtInvenWindow.right = GetNHApp()->rtMenuWindow.right;
        GetNHApp()->rtInvenWindow.bottom = GetNHApp()->rtMenuWindow.bottom;

        /* adjust map window size only if perm_invent is set (and, for
           NetHack Modern, the panel isn't hidden) */
        if (iflags.perm_invent && !mswin_inven_hidden)
            GetNHApp()->rtMapWindow.right = GetNHApp()->rtMenuWindow.left;
    }

    if (iflags.fx_theme && iflags.fx_msg_overlay) /* NetHack Modern */
        SetRect(&GetNHApp()->rtMsgWindow, 0, 0, 0, 0);

    /* go through the windows list and adjust sizes */
    for (i = 0; i < MAXWINDOWS; i++) {
        if (GetNHApp()->windowlist[i].win
            && !GetNHApp()->windowlist[i].dead) {
            RECT rt;
            /* kludge - inventory window should have its own type (same as
               menu-text
               as a matter of fact) */
            if (iflags.perm_invent && i == WIN_INVEN) {
                mswin_get_window_placement(NHW_INVEN, &rt);
            } else {
                mswin_get_window_placement(GetNHApp()->windowlist[i].type,
                                           &rt);
            }

            MoveWindow(GetNHApp()->windowlist[i].win, rt.left, rt.top,
                       rt.right - rt.left, rt.bottom - rt.top, TRUE);
            if (iflags.perm_invent && i == WIN_INVEN) /* NetHack Modern */
                ShowWindow(GetNHApp()->windowlist[i].win,
                           mswin_inven_hidden ? SW_HIDE : SW_SHOW);
        }
    }
    if (IsWindow(changed_child))
        SetForegroundWindow(changed_child);
    nhUse(data);
}

VOID CALLBACK FuzzTimerProc( _In_ HWND     hwnd,
    _In_ UINT     uMsg, _In_ UINT_PTR idEvent,
    _In_ DWORD    dwTime);

VOID CALLBACK FuzzTimerProc(
    _In_ HWND     hwnd,
    _In_ UINT     uMsg UNUSED,
    _In_ UINT_PTR idEvent UNUSED,
    _In_ DWORD    dwTime UNUSED)
{
        INPUT input[16];
        int i_pos = 0;
        int c = randomkey();
        SHORT k = VkKeyScanA(c);
        BOOL gen_alt = (rn2(50) == 0) && isalpha(c);

        if (!iflags.debug_fuzzer) {
            KillTimer(hwnd, IDT_FUZZ_TIMER);
            return;
        }

        if (!GetFocus())
            return;

        ZeroMemory(input, sizeof(input));
        if (gen_alt) {
            input[i_pos].type = INPUT_KEYBOARD;
            input[i_pos].ki.dwFlags = KEYEVENTF_SCANCODE;
            input[i_pos].ki.wScan = MapVirtualKey(VK_MENU, 0);
            i_pos++;
        }

        if (HIBYTE(k) & 1) {
            input[i_pos].type = INPUT_KEYBOARD;
            input[i_pos].ki.dwFlags = KEYEVENTF_SCANCODE;
            input[i_pos].ki.wScan = MapVirtualKey(VK_LSHIFT, 0);
            i_pos++;
        }

        input[i_pos].type = INPUT_KEYBOARD;
        input[i_pos].ki.dwFlags = KEYEVENTF_SCANCODE;
        input[i_pos].ki.wScan = MapVirtualKey(LOBYTE(k), 0);
        i_pos++;

        if (HIBYTE(k) & 1) {
            input[i_pos].type = INPUT_KEYBOARD;
            input[i_pos].ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
            input[i_pos].ki.wScan = MapVirtualKey(VK_LSHIFT, 0);
            i_pos++;
        }
        if (gen_alt) {
            input[i_pos].type = INPUT_KEYBOARD;
            input[i_pos].ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
            input[i_pos].ki.wScan = MapVirtualKey(VK_MENU, 0);
            i_pos++;
        }
        SendInput(i_pos, input, sizeof(input[0]));
}

LRESULT
onWMCommand(HWND hWnd, WPARAM wParam, LPARAM lParam)
{
    int wmId, wmEvent;
    PNHMainWindow data;

    UNREFERENCED_PARAMETER(lParam);

    data = (PNHMainWindow) GetWindowLongPtr(hWnd, GWLP_USERDATA);
    wmId = LOWORD(wParam);
    wmEvent = HIWORD(wParam);

    // Parse the menu selections:
    switch (wmId) {
    case IDM_ABOUT:
        mswin_display_splash_window(TRUE);
        break;

    case IDM_FUZZ:
        if (iflags.debug_fuzzer)
            KillTimer(hWnd, IDT_FUZZ_TIMER);
        else
            SetTimer(hWnd, IDT_FUZZ_TIMER, 10, FuzzTimerProc);
        iflags.debug_fuzzer = !iflags.debug_fuzzer;
        break;
    case IDM_EXIT:
        if (iflags.debug_fuzzer)
            break;
        done2();
        break;

    case IDM_SAVE:
        if (iflags.debug_fuzzer)
            break;
        if (!program_state.gameover && !program_state.done_hup)
            dosave();
        else
            MessageBeep(0);
        break;

    case IDM_MAP_TILES:
    case IDM_MAP_ASCII4X6:
    case IDM_MAP_ASCII6X8:
    case IDM_MAP_ASCII8X8:
    case IDM_MAP_ASCII16X8:
    case IDM_MAP_ASCII7X12:
    case IDM_MAP_ASCII8X12:
    case IDM_MAP_ASCII12X16:
    case IDM_MAP_ASCII16X12:
    case IDM_MAP_ASCII10X18:
        mswin_select_map_mode(menuid2mapmode(wmId));
        break;

    case IDM_MAP_ZOOM_IN:
        mswin_map_zoom(1);
        break;
    case IDM_MAP_ZOOM_OUT:
        mswin_map_zoom(-1);
        break;
    case IDM_MAP_ZOOM_AUTO:
        mswin_map_zoom(0);
        break;

    case IDM_MAP_FIT_TO_SCREEN:
        if (IS_MAP_FIT_TO_SCREEN(iflags.wc_map_mode)) {
            mswin_select_map_mode(IS_MAP_ASCII(iflags.wc_map_mode)
                                      ? data->mapAcsiiModeSave
                                      : MAP_MODE_TILES);
        } else {
            mswin_select_map_mode(IS_MAP_ASCII(iflags.wc_map_mode)
                                      ? MAP_MODE_ASCII_FIT_TO_SCREEN
                                      : MAP_MODE_TILES_FIT_TO_SCREEN);
        }
        break;

    case IDM_SETTING_SCREEN_TO_CLIPBOARD: {
        char *p = NULL;
#ifdef ENHANCED_SYMBOLS
        WCHAR *wp = NULL;
#endif
        unsigned chr_size = 1;
        size_t len;
        HANDLE hglbCopy;

#ifdef ENHANCED_SYMBOLS
        if (SYMHANDLING(H_UTF8)) {
            wp = nh_compose_unicode_screenshot();
            if (!wp)
                return 0;
            len = wcslen(wp);
            chr_size = sizeof(WCHAR);
        } else
#endif
        {
            p = nh_compose_ascii_screenshot();
            if (!p)
                return 0;
            len = strlen(p);
        }

        if (!OpenClipboard(hWnd)) {
            NHMessageBox(hWnd, TEXT("Cannot open clipboard"),
                         MB_OK | MB_ICONERROR);
            free(p);
#ifdef ENHANCED_SYMBOLS
            free(wp);
#endif
            return 0;
        }

        EmptyClipboard();

        hglbCopy = GlobalAlloc(GMEM_MOVEABLE, (len + 1) * chr_size);
        if (hglbCopy == NULL) {
            CloseClipboard();
            free(p);
#ifdef ENHANCED_SYMBOLS
            free(wp);
#endif
            return FALSE;
        }

#ifdef ENHANCED_SYMBOLS
        if (SYMHANDLING(H_UTF8)) {
            WCHAR *p_copy;

            if ((p_copy = (WCHAR *) GlobalLock(hglbCopy)) != 0) {
                wcsncpy(p_copy, wp, len);
                p_copy[len] = 0; // null character
            }
        } else {
#endif
            char *p_copy;

            if ((p_copy = (char *) GlobalLock(hglbCopy)) != 0) {
                strncpy(p_copy, p, len);
                p_copy[len] = 0; // null character
            }
#ifdef ENHANCED_SYMBOLS
        }
#endif
        GlobalUnlock(hglbCopy);

#ifdef ENHANCED_SYMBOLS
        if (SYMHANDLING(H_UTF8))
            SetClipboardData(CF_UNICODETEXT, hglbCopy);
        else
#endif
            SetClipboardData(SYMHANDLING(H_IBM) ? CF_OEMTEXT : CF_TEXT, hglbCopy);

        CloseClipboard();

        free(p);
#ifdef ENHANCED_SYMBOLS
        free(wp);
#endif
    } break;

    case IDM_SETTING_SCREEN_TO_FILE: {
        OPENFILENAME ofn;
        TCHAR filename[1024];
        TCHAR whackdir[MAX_PATH];
        FILE *pFile;
        char *text;
        wchar_t *wtext;
        int tlen = 0;

        if (iflags.debug_fuzzer)
            break;

        ZeroMemory(filename, sizeof(filename));
        ZeroMemory(&ofn, sizeof(ofn));
        ofn.lStructSize = sizeof(OPENFILENAME);
        ofn.hwndOwner = hWnd;
        ofn.hInstance = GetNHApp()->hApp;
        ofn.lpstrFilter = TEXT("Text Files (*.txt)\x0*.txt\x0")
            TEXT("All Files (*.*)\x0*.*\x0") TEXT("\x0\x0");
        ofn.lpstrCustomFilter = NULL;
        ofn.nMaxCustFilter = 0;
        ofn.nFilterIndex = 1;
        ofn.lpstrFile = filename;
        ofn.nMaxFile = SIZE(filename);
        ofn.lpstrFileTitle = NULL;
        ofn.nMaxFileTitle = 0;
        ofn.lpstrInitialDir = NH_A2W(gh.hackdir, whackdir, MAX_PATH);
        ofn.lpstrTitle = NULL;
        ofn.Flags = OFN_LONGNAMES | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        ofn.nFileOffset = 0;
        ofn.nFileExtension = 0;
        ofn.lpstrDefExt = TEXT("txt");
        ofn.lCustData = 0;
        ofn.lpfnHook = 0;
        ofn.lpTemplateName = 0;

        if (!GetSaveFileName(&ofn))
            return FALSE;

#ifdef ENHANCED_SYMBOLS
        if (SYMHANDLING(H_UTF8)) {
            text = NULL;
            wtext = nh_compose_unicode_screenshot();
            if (!wtext)
                return FALSE;
            tlen = wcslen(wtext);
        } else
#endif
        {
            text = nh_compose_ascii_screenshot();
            if (!text)
                return FALSE;
            tlen = strlen(text);
            wtext = (wchar_t *) malloc(tlen * sizeof(wchar_t));
            if (wtext) {
                MultiByteToWideChar(NH_CODEPAGE, 0, text, -1, wtext, tlen);
            }
        }

        filename[SIZE(filename) - 1] = '\0';
        pFile = _tfopen(filename, TEXT("wt+,ccs=UTF-8"));
        if (!pFile) {
            TCHAR buf[4096];
            nh_stprintf(buf, sizeof buf,
			TEXT("Cannot open %s for writing!"), filename);
            NHMessageBox(hWnd, buf, MB_OK | MB_ICONERROR);
            if (text)
                free(text);
            if (wtext)
                free(wtext);
            return FALSE;
        }

        if (wtext) {
            fwrite(wtext, tlen * sizeof(wchar_t), 1, pFile);
            fclose(pFile);
            free(wtext);
        }
        if (text)
            free(text);
    } break;

    case IDM_NHMODE: {
        GetNHApp()->regNetHackMode = GetNHApp()->regNetHackMode ? 0 : 1;
        mswin_menu_check_intf_mode();
        mswin_apply_window_style_all();
        break;
    }
    case IDM_CLEARSETTINGS: {
        mswin_destroy_reg();
        /* Notify the user that windows settings will not be saved this time.
         */
        NHMessageBox(GetNHApp()->hMainWnd,
                     TEXT("Your Windows Settings will not be stored when you "
                          "exit this time."),
                     MB_OK | MB_ICONINFORMATION);
        break;
    }

    case IDM_SETTING_AUTOLAYOUT:
        GetNHApp()->bAutoLayout = !GetNHApp()->bAutoLayout;
        mswin_layout_main_window(NULL);

        /* Update menu item check-mark */
        CheckMenuItem(GetMenu(GetNHApp()->hMainWnd), IDM_SETTING_AUTOLAYOUT,
                      GetNHApp()->bAutoLayout ? MF_CHECKED : MF_UNCHECKED);
        break;

    case IDM_SETTING_LOCKWINDOWS:
        nhlock_windows(!GetNHApp()->bWindowsLocked);
        break;

    case IDM_HELP_LONG:
        display_file(HELP, TRUE);
        break;

    case IDM_HELP_COMMANDS:
        display_file(SHELP, TRUE);
        break;

    case IDM_HELP_HISTORY:
        (void) dohistory();
        break;

    case IDM_HELP_INFO_CHAR:
        (void) dowhatis();
        break;

    case IDM_HELP_INFO_KEY:
        (void) dowhatdoes();
        break;

    case IDM_HELP_OPTIONS:
        option_help();
        break;

    case IDM_HELP_OPTIONS_LONG:
        display_file(OPTIONFILE, TRUE);
        break;

    case IDM_HELP_EXTCMD:
        (void) doextlist();
        break;

    case IDM_HELP_LICENSE:
        display_file(LICENSE, TRUE);
        break;

    case IDM_HELP_PORTHELP:
        display_file(PORT_HELP, TRUE);
        break;

    default:
        return 1;
    }
    nhUse(wmEvent);
    return 0;
}

// Message handler for about box.
LRESULT CALLBACK
About(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    char buf[BUFSZ];
    TCHAR wbuf[BUFSZ];
    RECT main_rt, dlg_rt;
    SIZE dlg_sz;

    UNREFERENCED_PARAMETER(lParam);

    switch (message) {
    case WM_INITDIALOG:
        getversionstring(buf, sizeof buf);
        SetDlgItemText(hDlg, IDC_ABOUT_VERSION,
                       NH_A2W(buf, wbuf, sizeof(wbuf)));

        Sprintf(buf, "%s\n%s\n%s\n%s",
                COPYRIGHT_BANNER_A, COPYRIGHT_BANNER_B,
                nomakedefs.copyright_banner_c, COPYRIGHT_BANNER_D);
        SetDlgItemText(hDlg, IDC_ABOUT_COPYRIGHT,
                       NH_A2W(buf, wbuf, sizeof(wbuf)));

        /* center dialog in the main window */
        GetWindowRect(GetNHApp()->hMainWnd, &main_rt);
        GetWindowRect(hDlg, &dlg_rt);
        dlg_sz.cx = dlg_rt.right - dlg_rt.left;
        dlg_sz.cy = dlg_rt.bottom - dlg_rt.top;

        dlg_rt.left = (main_rt.left + main_rt.right - dlg_sz.cx) / 2;
        dlg_rt.right = dlg_rt.left + dlg_sz.cx;
        dlg_rt.top = (main_rt.top + main_rt.bottom - dlg_sz.cy) / 2;
        dlg_rt.bottom = dlg_rt.top + dlg_sz.cy;
        MoveWindow(hDlg, (main_rt.left + main_rt.right - dlg_sz.cx) / 2,
                   (main_rt.top + main_rt.bottom - dlg_sz.cy) / 2, dlg_sz.cx,
                   dlg_sz.cy, TRUE);

        return TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
            EndDialog(hDlg, LOWORD(wParam));
            return TRUE;
        }
        break;
    }
    return FALSE;
}

void
mswin_menu_check_intf_mode(void)
{
    HMENU hMenu = GetMenu(GetNHApp()->hMainWnd);

    if (GetNHApp()->regNetHackMode)
        CheckMenuItem(hMenu, IDM_NHMODE, MF_CHECKED);
    else
        CheckMenuItem(hMenu, IDM_NHMODE, MF_UNCHECKED);
}

void
mswin_select_map_mode(int mode)
{
    PNHMainWindow data;
    winid map_id;

    map_id = WIN_MAP;
    data =
        (PNHMainWindow) GetWindowLongPtr(GetNHApp()->hMainWnd, GWLP_USERDATA);

    if (!data) {
#if (NH_DEVEL_STATUS != NH_STATUS_RELEASED && NH_DEVEL_STATUS != NH_STATUS_POSTRELEASE)
        impossible("data is null in %s:%d", __func__, __LINE__);
#endif
        return;
    }

    /* override for Rogue level */
    if (Is_rogue_level(&u.uz) && !IS_MAP_ASCII(mode))
        return;

    /* set map mode menu mark */
    if (IS_MAP_ASCII(mode)) {
        CheckMenuRadioItem(
            GetMenu(GetNHApp()->hMainWnd), IDM_MAP_TILES, IDM_MAP_ASCII10X18,
            mapmode2menuid(IS_MAP_FIT_TO_SCREEN(mode) ? data->mapAcsiiModeSave
                                                      : mode),
            MF_BYCOMMAND);
    } else {
        CheckMenuRadioItem(GetMenu(GetNHApp()->hMainWnd), IDM_MAP_TILES,
                           IDM_MAP_ASCII10X18, mapmode2menuid(MAP_MODE_TILES),
                           MF_BYCOMMAND);
    }

    /* set fit-to-screen mode mark */
    CheckMenuItem(GetMenu(GetNHApp()->hMainWnd), IDM_MAP_FIT_TO_SCREEN,
                  MF_BYCOMMAND | (IS_MAP_FIT_TO_SCREEN(mode) ? MF_CHECKED
                                                             : MF_UNCHECKED));

    if (IS_MAP_ASCII(iflags.wc_map_mode)
        && !IS_MAP_FIT_TO_SCREEN(iflags.wc_map_mode)) {
        data->mapAcsiiModeSave = iflags.wc_map_mode;
    }

    iflags.wc_map_mode = mode;

    /*
    ** first, check if WIN_MAP has been initialized.
    ** If not - attempt to retrieve it by type, then check it again
    */
    if (map_id == WIN_ERR)
        map_id = mswin_winid_from_type(NHW_MAP);
    if (map_id != WIN_ERR)
        mswin_map_mode(mswin_hwnd_from_winid(map_id), mode);
}

static struct t_menu2mapmode {
    int menuID;
    int mapMode;
} _menu2mapmode[] = { { IDM_MAP_TILES, MAP_MODE_TILES },
                      { IDM_MAP_ASCII4X6, MAP_MODE_ASCII4x6 },
                      { IDM_MAP_ASCII6X8, MAP_MODE_ASCII6x8 },
                      { IDM_MAP_ASCII8X8, MAP_MODE_ASCII8x8 },
                      { IDM_MAP_ASCII16X8, MAP_MODE_ASCII16x8 },
                      { IDM_MAP_ASCII7X12, MAP_MODE_ASCII7x12 },
                      { IDM_MAP_ASCII8X12, MAP_MODE_ASCII8x12 },
                      { IDM_MAP_ASCII12X16, MAP_MODE_ASCII12x16 },
                      { IDM_MAP_ASCII16X12, MAP_MODE_ASCII16x12 },
                      { IDM_MAP_ASCII10X18, MAP_MODE_ASCII10x18 },
                      { IDM_MAP_FIT_TO_SCREEN, MAP_MODE_ASCII_FIT_TO_SCREEN },
                      { -1, -1 } };

int
menuid2mapmode(int menuid)
{
    struct t_menu2mapmode *p;
    for (p = _menu2mapmode; p->mapMode != -1; p++)
        if (p->menuID == menuid)
            return p->mapMode;
    return -1;
}

int
mapmode2menuid(int map_mode)
{
    struct t_menu2mapmode *p;
    for (p = _menu2mapmode; p->mapMode != -1; p++)
        if (p->mapMode == map_mode)
            return p->menuID;
    return -1;
}

void
nhlock_windows(BOOL lock)
{
    /* update menu */
    GetNHApp()->bWindowsLocked = lock;
    CheckMenuItem(GetMenu(GetNHApp()->hMainWnd), IDM_SETTING_LOCKWINDOWS,
                  MF_BYCOMMAND | (lock ? MF_CHECKED : MF_UNCHECKED));

    /* restyle windows */
    mswin_apply_window_style_all();
}

void
mswin_apply_window_style(HWND hwnd) {
    DWORD style = 0, exstyle = 0;

    style = GetWindowLong(hwnd, GWL_STYLE);
    exstyle = GetWindowLong(hwnd, GWL_EXSTYLE);

    if( !GetNHApp()->bWindowsLocked ) {
        style = WS_CHILD|WS_CLIPSIBLINGS|WS_CAPTION|WS_SIZEBOX|(style & (WS_VISIBLE|WS_VSCROLL|WS_HSCROLL));
        exstyle = WS_EX_WINDOWEDGE;
    } else if (GetNHApp()->regNetHackMode) {
        /* do away borders */
        style = WS_CHILD|WS_CLIPSIBLINGS|(style & (WS_VISIBLE|WS_VSCROLL|WS_HSCROLL));
        exstyle = 0;
    } else {
        style = WS_CHILD|WS_CLIPSIBLINGS|WS_THICKFRAME|(style & (WS_VISIBLE|WS_VSCROLL|WS_HSCROLL));
        exstyle = WS_EX_WINDOWEDGE;
    }

    SetWindowLong(hwnd, GWL_STYLE, style);
    SetWindowLong(hwnd, GWL_EXSTYLE, exstyle);
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOCOPYBITS);
}

void
mswin_apply_window_style_all(void)
{
    int i;
    for (i = 0; i < MAXWINDOWS; i++) {
        if (IsWindow(GetNHApp()->windowlist[i].win)
            && !GetNHApp()->windowlist[i].dead) {
            mswin_apply_window_style(GetNHApp()->windowlist[i].win);
        }
    }
    mswin_layout_main_window(NULL);
}

// returns strdup() created pointer - callee assumes the ownership
char *
nh_compose_ascii_screenshot(void)
{
    char *retval;
    PMSNHMsgGetText text;

    retval = (char *) malloc(3 * TEXT_BUFFER_SIZE);

    text =
        (PMSNHMsgGetText) malloc(sizeof(MSNHMsgGetText) + TEXT_BUFFER_SIZE);
    if (text && retval) {
        text->max_size =
            TEXT_BUFFER_SIZE
            - 1; /* make sure we always have 0 at the end of the buffer */

        ZeroMemory(text->buffer, TEXT_BUFFER_SIZE);
        SendMessage(mswin_hwnd_from_winid(WIN_MESSAGE), WM_MSNH_COMMAND,
                    (WPARAM) MSNH_MSG_GETTEXT, (LPARAM) text);
        strcpy(retval, text->buffer);

        ZeroMemory(text->buffer, TEXT_BUFFER_SIZE);
        SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_MSNH_COMMAND,
                    (WPARAM) MSNH_MSG_GETTEXT, (LPARAM) text);
        strcat(retval, text->buffer);

        ZeroMemory(text->buffer, TEXT_BUFFER_SIZE);
        SendMessage(mswin_hwnd_from_winid(WIN_STATUS), WM_MSNH_COMMAND,
                    (WPARAM) MSNH_MSG_GETTEXT, (LPARAM) text);
        strcat(retval, text->buffer);

        free(text);
    }
    return retval;
}

int
get_approx_display_cols(void)
{
    return GetSystemMetrics(SM_CXSCREEN) / 8;
}

int
get_approx_display_rows(void)
{
    return GetSystemMetrics(SM_CYSCREEN) / 12;
}


#ifdef ENHANCED_SYMBOLS
// returns malloc() created pointer - callee assumes the ownership
static WCHAR *
nh_compose_unicode_screenshot(void)
{
    WCHAR *retval;
    PMSNHMsgGetText text;
    PMSNHMsgGetWideText wtext;
    size_t retsize;
    const size_t max_size = 3 * TEXT_BUFFER_SIZE;

    retval = (WCHAR *) malloc(max_size * sizeof(WCHAR));
    retsize = 0;

    text =
        (PMSNHMsgGetText) malloc(sizeof(MSNHMsgGetText) + TEXT_BUFFER_SIZE);
    if (text && retval) {
        text->max_size =
            TEXT_BUFFER_SIZE
            - 1; /* make sure we always have 0 at the end of the buffer */

        wtext = (PMSNHMsgGetWideText) malloc(
            sizeof(MSNHMsgGetWideText) + TEXT_BUFFER_SIZE * sizeof(WCHAR));
        if (wtext) {
            wtext->max_size =
                TEXT_BUFFER_SIZE
                - 1; /* make sure we always have 0 at the end of the buffer */

            ZeroMemory(text->buffer, TEXT_BUFFER_SIZE);
            SendMessage(mswin_hwnd_from_winid(WIN_MESSAGE), WM_MSNH_COMMAND,
                        (WPARAM) MSNH_MSG_GETTEXT, (LPARAM) text);
            retsize += MultiByteToWideChar(
                CP_ACP, 0, text->buffer, strlen(text->buffer),
                retval + retsize, max_size - retsize);

            ZeroMemory(wtext->buffer, TEXT_BUFFER_SIZE * sizeof(WCHAR));
            SendMessage(mswin_hwnd_from_winid(WIN_MAP), WM_MSNH_COMMAND,
                        (WPARAM) MSNH_MSG_GETWIDETEXT, (LPARAM) wtext);
            wcsncpy(retval + retsize, wtext->buffer, max_size - retsize - 1);
            retsize += wcslen(retval + retsize);

            ZeroMemory(text->buffer, TEXT_BUFFER_SIZE);
            SendMessage(mswin_hwnd_from_winid(WIN_STATUS), WM_MSNH_COMMAND,
                        (WPARAM) MSNH_MSG_GETTEXT, (LPARAM) text);
            retsize += MultiByteToWideChar(
                CP_ACP, 0, text->buffer, strlen(text->buffer),
                retval + retsize, max_size - retsize);
            retval[retsize] = L'\0';
            free(wtext);
        }
        free(text);
    }
    return retval;
}
#endif

/* ------------------------------------------------------------------ */
/* NetHack Modern (Phase 4c): a dark title bar and a topic menu bar in
   place of the light Win32 menu. Each topic opens a dark drop-down; an
   entry shows its key and choosing it sends exactly that key, so the
   menus teach the keys. */

#define TB_KEYS 1     /* send 'keys' to the game */
#define TB_CMD 2      /* a main-window menu command (IDM_*) */
#define TB_ZOOM 3     /* map zoom: arg +1, -1, 0 */
#define TB_SEP 4
#define TB_INVEN 5    /* show or hide the inventory panel */
#define TB_VOLUME 6   /* arg: 1/2 effects up/down, 3/4 ambience up/down */
#define TB_BARSTYLE 7 /* arg: the fx_bar_style to use */
#define TB_BARBORDER 8 /* turn the HP/Pw bar outline on or off */
#define TB_SHADE 9    /* arg: fx_shade 0..3, or 4 for lighting off */
#define TB_MSGPOS 10  /* arg: fx_msg_pos 0..5 */
#define TB_TILES 11   /* arg: 0 built-in tiles, 1 pick a tile file */
#define TB_MISSILES 12 /* missiles point where they fly, or not */
#define TB_UPDNOW 13   /* look for a newer NetHack Modern now */
#define TB_UPDAUTO 14  /* fx_check_updates: look on the title screen */
#define TB_LOWHP 15    /* fx_low_hp_pulse: red edges when low on HP */

extern void ma_apply_volumes(void);  /* masound.c */
extern void ma_volume_preview(void);

struct tb_item {
    const char *label;
    const char *hint;   /* the key, as shown */
    int kind;
    const char *keys;   /* TB_KEYS */
    int arg;            /* TB_CMD / TB_ZOOM */
};

#define TBK(l, h, k) { l, h, TB_KEYS, k, 0 }
#define TBC(l, h, id) { l, h, TB_CMD, NULL, id }
#define TBZ(l, h, d) { l, h, TB_ZOOM, NULL, d }
#define TBSEP { NULL, NULL, TB_SEP, NULL, 0 }
#define META(c) "\x1b" c   /* marked for Meta (see tb_send) */

static const struct tb_item tb_game[] = {
    TBK("Save and quit", "S", "S"),
    TBC("Quit without saving", "", IDM_EXIT),
    TBSEP,
    TBK("Options", "O", "O"),
    TBK("All options", "m O", "mO"),
    TBSEP,
    { "Sound louder", "", TB_VOLUME, NULL, 1 },
    { "Sound quieter", "", TB_VOLUME, NULL, 2 },
    { "Ambience louder", "", TB_VOLUME, NULL, 3 },
    { "Ambience quieter", "", TB_VOLUME, NULL, 4 },
};
static const struct tb_item tb_view[] = {
    TBZ("Zoom in", "Ctrl+=", 1),
    TBZ("Zoom out", "Ctrl+-", -1),
    TBZ("Whole level", "Ctrl+0", 0),
    { "Show or hide inventory", "", TB_INVEN, NULL, 0 },
    TBSEP,
    { "Bars: flat", "", TB_BARSTYLE, NULL, 0 },
    { "Bars: smooth", "", TB_BARSTYLE, NULL, 1 },
    { "Bars: gloss", "", TB_BARSTYLE, NULL, 2 },
    { "Bars: striped", "", TB_BARSTYLE, NULL, 3 },
    { "Bars: bevel", "", TB_BARSTYLE, NULL, 4 },
    { "Bar border", "", TB_BARBORDER, NULL, 0 },
    TBSEP,
    { "Shade: light", "", TB_SHADE, NULL, 0 },
    { "Shade: medium", "", TB_SHADE, NULL, 1 },
    { "Shade: dark", "", TB_SHADE, NULL, 2 },
    { "Shade: deep", "", TB_SHADE, NULL, 3 },
    { "Lighting off", "", TB_SHADE, NULL, 4 },
    TBSEP,
    { "Messages: top left", "", TB_MSGPOS, NULL, 0 },
    { "Messages: top centre", "", TB_MSGPOS, NULL, 1 },
    { "Messages: top right", "", TB_MSGPOS, NULL, 2 },
    { "Messages: bottom left", "", TB_MSGPOS, NULL, 3 },
    { "Messages: bottom centre", "", TB_MSGPOS, NULL, 4 },
    { "Messages: bottom right", "", TB_MSGPOS, NULL, 5 },
    TBSEP,
    { "Tiles: built-in", "", TB_TILES, NULL, 0 },
    { "Tiles: from file...", "", TB_TILES, NULL, 1 },
    { "Projectiles point where they fly", "", TB_MISSILES, NULL, 0 },
    { "Low HP warning", "", TB_LOWHP, NULL, 0 },
    TBSEP,
    TBC("Tiles", "", IDM_MAP_TILES),
    TBC("ASCII", "", IDM_MAP_ASCII12X16),
    TBSEP,
    TBK("Previous messages", "Ctrl+P", "\x10"),
    TBK("Dungeon overview", "Ctrl+O", "\x0f"),
};
static const struct tb_item tb_move[] = {
    TBK("Search", "s", "s"),
    TBK("Rest a turn", ".", "."),
    TBK("Go up", "<", "<"),
    TBK("Go down", ">", ">"),
    TBK("Travel", "_", "_"),
    TBSEP,
    TBK("Kick", "Ctrl+D", "\x04"),
    TBK("Jump", "M-j", META("j")),
    TBK("Sit", "M-s", META("s")),
};
static const struct tb_item tb_items[] = {
    TBK("Inventory", "i", "i"),
    TBK("Pick up", ",", ","),
    TBK("Drop", "d", "d"),
    TBK("Drop several", "D", "D"),
    TBSEP,
    TBK("Eat", "e", "e"),
    TBK("Quaff", "q", "q"),
    TBK("Read", "r", "r"),
    TBK("Apply", "a", "a"),
    TBK("Throw", "t", "t"),
    TBK("Fire", "f", "f"),
    TBSEP,
    TBK("Loot", "M-l", META("l")),
    TBK("Dip", "M-d", META("d")),
    TBK("Name or call", "M-n", META("n")),
    TBK("Adjust letters", "M-a", META("a")),
};
static const struct tb_item tb_gear[] = {
    TBK("Wield", "w", "w"),
    TBK("Swap weapons", "x", "x"),
    TBK("Quiver", "Q", "Q"),
    TBSEP,
    TBK("Wear", "W", "W"),
    TBK("Take off", "T", "T"),
    TBK("Put on", "P", "P"),
    TBK("Remove", "R", "R"),
    TBSEP,
    TBK("Show equipment", "*", "*"),
};
static const struct tb_item tb_act[] = {
    TBK("Open", "o", "o"),
    TBK("Close", "c", "c"),
    TBK("Force a lock", "M-f", META("f")),
    TBK("Untrap", "M-u", META("u")),
    TBK("Engrave", "E", "E"),
    TBSEP,
    TBK("Chat", "M-c", META("c")),
    TBK("Pay", "p", "p"),
    TBK("Pray", "M-p", META("p")),
    TBK("Offer", "M-o", META("o")),
};
static const struct tb_item tb_magic[] = {
    TBK("Cast a spell", "Z", "Z"),
    TBK("Known spells", "+", "+"),
    TBK("Zap a wand", "z", "z"),
    TBSEP,
    TBK("Turn undead", "M-t", META("t")),
    TBK("Invoke", "M-i", META("i")),
    TBK("Enhance skills", "M-e", META("e")),
};
static const struct tb_item tb_info[] = {
    TBK("Attributes", "Ctrl+X", "\x18"),
    TBK("Look here", ":", ":"),
    TBK("Far look", ";", ";"),
    TBK("What is a symbol", "/", "/"),
    TBK("Discoveries", "\\", "\\"),
    TBK("Conduct", "M-C", META("C")),
    TBSEP,
    TBK("Help", "?", "?"),
};
static const struct tb_item tb_help[] = {
    TBC("List of commands", "", IDM_HELP_COMMANDS),
    TBC("Extended commands", "", IDM_HELP_EXTCMD),
    TBC("Game options", "", IDM_HELP_OPTIONS),
    TBC("Long description of the game", "", IDM_HELP_LONG),
    TBC("NetHack for Windows", "", IDM_HELP_PORTHELP),
    TBSEP,
    { "Check for updates", "", TB_UPDNOW, NULL, 0 },
    { "Check at startup", "", TB_UPDAUTO, NULL, 0 },
    TBSEP,
    TBC("About", "", IDM_ABOUT),
};
#undef TBK
#undef TBC
#undef TBZ
#undef TBSEP

static const struct tb_topic {
    const char *name;
    const struct tb_item *items;
    int n;
} tb_topics[] = {
    { "Game", tb_game, SIZE(tb_game) },
    { "View", tb_view, SIZE(tb_view) },
    { "Move", tb_move, SIZE(tb_move) },
    { "Items", tb_items, SIZE(tb_items) },
    { "Gear", tb_gear, SIZE(tb_gear) },
    { "Act", tb_act, SIZE(tb_act) },
    { "Magic", tb_magic, SIZE(tb_magic) },
    { "Info", tb_info, SIZE(tb_info) },
    { "Help", tb_help, SIZE(tb_help) },
};
#define TB_NTOPIC SIZE(tb_topics)

static HWND tb_hwnd_ref; /* (the topic bar, set when it's made) */

void
mswin_toggle_inven_panel(void)
{
    mswin_inven_hidden = !mswin_inven_hidden;
    fx_options_remember(); /* kept in nethackmodern.rc at once */
    mswin_layout_main_window(NULL);
    if (tb_hwnd_ref)
        InvalidateRect(tb_hwnd_ref, NULL, FALSE);
}

static HWND tb_hwnd;
static int tb_hot = -1, tb_open = -1;
static int tb_x[TB_NTOPIC + 1]; /* topic left edges, and the end */
static RECT tb_inv;             /* the inventory toggle */
static char tb_toast[40];       /* a passing note, e.g. "Sound 70%" */

int
mswin_topbar_height(void)
{
    HDC hdc;
    cached_font *f;
    int h;

    if (!tb_hwnd)
        return 0;
    /* not before the font sizes are settled: fonts are made once and
       kept, so measuring too early would fix every menu at a tiny size */
    if (iflags.wc_fontsiz_menu < NHFONT_SIZE_MIN
        || iflags.wc_fontsiz_menu > NHFONT_SIZE_MAX)
        return 24;
    hdc = GetDC(tb_hwnd);
    f = mswin_get_font(NHW_MENU, ATR_NONE, hdc, FALSE);
    h = f->height + f->height / 2 + 2;
    ReleaseDC(tb_hwnd, hdc);
    return h;
}

void
mswin_topbar_place(int width)
{
    if (tb_hwnd) {
        MoveWindow(tb_hwnd, 0, 0, width, mswin_topbar_height(), TRUE);
        InvalidateRect(tb_hwnd, NULL, TRUE); /* all of it, not just what
                                                a resize uncovered */
    }
}

static void
tb_send(const char *keys)
{
    const unsigned char *p;

    for (p = (const unsigned char *) keys; *p; p++) {
        if (*p == 0x1b && p[1]) { /* Meta + the next key */
            p++;
            NHEVENT_KBD(M(*p));
        } else {
            NHEVENT_KBD(*p);
        }
    }
}

extern BOOL mswin_set_tileset(const char *, int, int);

/* NetHack Modern: the built-in tiles, or a tile image the player picks
   (in the game's own layout, 40 to a row); kept in nethackmodern.rc */
static void
tb_pick_tiles(int pick)
{
    if (!pick) {
        if (GetNHApp()->bmpMapTiles == GetNHApp()->bmpTiles)
            Strcpy(tb_toast, "Tiles: built-in");
        else if (mswin_set_tileset(NULL, 0, 0))
            Strcpy(tb_toast, "Tiles: built-in");
        cfg_remember_option("tile_file", "tile_file:none");
        cfg_remember_option("tile_width", NULL);
        cfg_remember_option("tile_height", NULL);
    } else {
        OPENFILENAME ofn;
        TCHAR filename[MAX_PATH], dir[MAX_PATH];
        char path[MAX_PATH], opt[MAX_PATH + 16], *sl;

        if (iflags.debug_fuzzer)
            return;
        ZeroMemory(filename, sizeof filename);
        ZeroMemory(&ofn, sizeof ofn);
        /* start where the current tile file is, else the game's folder */
        Strcpy(path, iflags.wc_tile_file ? iflags.wc_tile_file : gh.hackdir);
        if (iflags.wc_tile_file && (sl = strrchr(path, '\\')) != 0)
            *sl = '\0';
        ofn.lStructSize = sizeof ofn;
        ofn.hwndOwner = GetNHApp()->hMainWnd;
        ofn.hInstance = GetNHApp()->hApp;
        ofn.lpstrFilter = TEXT("Tile images (*.bmp)\x0*.bmp\x0")
            TEXT("All Files (*.*)\x0*.*\x0") TEXT("\x0\x0");
        ofn.nFilterIndex = 1;
        ofn.lpstrFile = filename;
        ofn.nMaxFile = SIZE(filename);
        ofn.lpstrInitialDir = NH_A2W(path, dir, MAX_PATH);
        ofn.lpstrTitle = TEXT("Choose a tile image");
        ofn.Flags = OFN_LONGNAMES | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST
                    | OFN_NOCHANGEDIR;
        if (!GetOpenFileName(&ofn))
            return;
        NH_W2A(filename, path, MAX_PATH);
        if (!mswin_set_tileset(path, 0, 0)) {
            Strcpy(tb_toast, "Those tiles won't do");
        } else {
            Sprintf(tb_toast, "Tiles: %dx%d", iflags.wc_tile_width,
                    iflags.wc_tile_height);
            Snprintf(opt, sizeof opt, "tile_file:%s", path);
            cfg_remember_option("tile_file", opt);
            Sprintf(opt, "tile_width:%d", iflags.wc_tile_width);
            cfg_remember_option("tile_width", opt);
            Sprintf(opt, "tile_height:%d", iflags.wc_tile_height);
            cfg_remember_option("tile_height", opt);
        }
    }
    SetTimer(tb_hwnd, 1, 1800, NULL);
    InvalidateRect(tb_hwnd, NULL, FALSE);
}

static void
tb_run(const struct tb_item *it)
{
    switch (it->kind) {
    case TB_KEYS:
        tb_send(it->keys);
        break;
    case TB_CMD:
        SendMessage(GetNHApp()->hMainWnd, WM_COMMAND,
                    MAKEWPARAM(it->arg, 0), 0);
        break;
    case TB_ZOOM:
        mswin_map_zoom(it->arg);
        break;
    case TB_INVEN:
        mswin_toggle_inven_panel();
        break;
    case TB_BARSTYLE: {
        static const char *const nm[] = { "flat", "smooth", "gloss",
                                          "striped", "bevel" };

        iflags.fx_bar_style = it->arg;
        if (IsWindow(mswin_hwnd_from_winid(WIN_STATUS)))
            InvalidateRect(mswin_hwnd_from_winid(WIN_STATUS), NULL, FALSE);
        Sprintf(tb_toast, "Bars: %s", nm[it->arg % 5]);
        {
            char opt[64];

            Sprintf(opt, "fx_bar_style:%s", nm[it->arg % 5]);
            cfg_remember_option("fx_bar_style", opt);
        }
        SetTimer(tb_hwnd, 1, 1800, NULL);
        InvalidateRect(tb_hwnd, NULL, FALSE);
        break;
    }
    case TB_TILES:
        tb_pick_tiles(it->arg);
        break;
    case TB_MISSILES:
        iflags.fx_turn_missiles = !iflags.fx_turn_missiles;
        Sprintf(tb_toast, "Pointing projectiles %s",
                iflags.fx_turn_missiles ? "on" : "off");
        cfg_remember_option("fx_turn_missiles", iflags.fx_turn_missiles
                                                    ? "fx_turn_missiles"
                                                    : "!fx_turn_missiles");
        SetTimer(tb_hwnd, 1, 1800, NULL);
        InvalidateRect(tb_hwnd, NULL, FALSE);
        break;
    case TB_LOWHP: /* (kept by fx_options_remember below) */
        iflags.fx_low_hp_pulse = !iflags.fx_low_hp_pulse;
        Sprintf(tb_toast, "Low HP warning %s",
                iflags.fx_low_hp_pulse ? "on" : "off");
        SetTimer(tb_hwnd, 1, 1800, NULL);
        InvalidateRect(tb_hwnd, NULL, FALSE);
        InvalidateRect(mswin_hwnd_from_winid(WIN_MAP), NULL, FALSE);
        break;
    case TB_UPDNOW:
        fxv_update_check_now(); /* (fxview.c) */
        break;
    case TB_UPDAUTO: /* (kept by fx_options_remember below) */
        iflags.fx_check_updates = !iflags.fx_check_updates;
        Sprintf(tb_toast, "Check at startup %s",
                iflags.fx_check_updates ? "on" : "off");
        SetTimer(tb_hwnd, 1, 1800, NULL);
        InvalidateRect(tb_hwnd, NULL, FALSE);
        break;
    case TB_MSGPOS: {
        static const char *const nm[] = { "top-left", "top-centre",
                                          "top-right", "bottom-left",
                                          "bottom-centre", "bottom-right" };
        HWND mw = mswin_hwnd_from_winid(WIN_MAP);
        char opt[64];

        iflags.fx_msg_pos = it->arg % 6;
        Sprintf(tb_toast, "Messages: %s", nm[iflags.fx_msg_pos]);
        Sprintf(opt, "fx_msg_pos:%s", nm[iflags.fx_msg_pos]);
        cfg_remember_option("fx_msg_pos", opt);
        if (mw && IsWindow(mw))
            InvalidateRect(mw, NULL, FALSE);
        SetTimer(tb_hwnd, 1, 1800, NULL);
        InvalidateRect(tb_hwnd, NULL, FALSE);
        break;
    }
    case TB_SHADE: {
        static const char *const nm[] = { "light", "medium", "dark", "deep" };
        HWND mw = mswin_hwnd_from_winid(WIN_MAP);
        char opt[64];

        if (it->arg >= 4) {
            iflags.fx_lighting = FALSE;
            Strcpy(tb_toast, "Lighting off");
            cfg_remember_option("fx_lighting", "!fx_lighting");
        } else {
            iflags.fx_shade = it->arg;
            Sprintf(tb_toast, "Shade: %s", nm[it->arg]);
            Sprintf(opt, "fx_shade:%s", nm[it->arg]);
            cfg_remember_option("fx_shade", opt);
            if (!iflags.fx_lighting) {
                iflags.fx_lighting = TRUE;
                cfg_remember_option("fx_lighting", "fx_lighting");
            }
        }
        if (mw && IsWindow(mw))
            InvalidateRect(mw, NULL, FALSE);
        SetTimer(tb_hwnd, 1, 1800, NULL);
        InvalidateRect(tb_hwnd, NULL, FALSE);
        break;
    }
    case TB_BARBORDER:
        iflags.fx_bar_border = !iflags.fx_bar_border;
        if (IsWindow(mswin_hwnd_from_winid(WIN_STATUS)))
            InvalidateRect(mswin_hwnd_from_winid(WIN_STATUS), NULL, FALSE);
        Sprintf(tb_toast, "Bar border %s", iflags.fx_bar_border ? "on" : "off");
        cfg_remember_option("fx_bar_border", iflags.fx_bar_border
                                                 ? "fx_bar_border"
                                                 : "!fx_bar_border");
        SetTimer(tb_hwnd, 1, 1800, NULL);
        InvalidateRect(tb_hwnd, NULL, FALSE);
        break;
    case TB_VOLUME: {
        int *v = (it->arg <= 2) ? &iflags.fx_volume
                                : &iflags.fx_ambience_volume;

        *v += (it->arg == 1 || it->arg == 3) ? 10 : -10;
        *v = max(0, min(100, *v));
        ma_apply_volumes();
        if (it->arg <= 2)
            ma_volume_preview();
        Sprintf(tb_toast, "%s %d%%", (it->arg <= 2) ? "Sound" : "Ambience",
                *v);
        {
            const char *on = (it->arg <= 2) ? "fx_volume" : "fx_ambience_volume";
            char opt[64];

            Sprintf(opt, "%s:%d", on, *v);
            cfg_remember_option(on, opt);
        }
        SetTimer(tb_hwnd, 1, 1800, NULL);
        InvalidateRect(tb_hwnd, NULL, FALSE);
        break;
    }
    }
    fx_options_remember(); /* anything a menu item changed, kept now */
    SetFocus(GetNHApp()->hMainWnd);
}

static void
tb_paint(HWND hWnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hWnd, &ps);
    RECT rc, r;
    HBRUSH bg = CreateSolidBrush(TH_BG_PANEL), line = CreateSolidBrush(TH_SEPARATOR),
           hot = CreateSolidBrush(TH_BG_HEADER);
    cached_font *f;
    HGDIOBJ of;
    int i, x = 10, pad;

    GetClientRect(hWnd, &rc);
    FillRect(hdc, &rc, bg);
    if (iflags.wc_fontsiz_menu < NHFONT_SIZE_MIN
        || iflags.wc_fontsiz_menu > NHFONT_SIZE_MAX) {
        /* too early to make the font (see mswin_topbar_height) */
        DeleteObject(bg);
        DeleteObject(line);
        DeleteObject(hot);
        EndPaint(hWnd, &ps);
        return;
    }
    f = mswin_get_font(NHW_MENU, ATR_NONE, hdc, FALSE);
    of = SelectObject(hdc, f->hFont);
    pad = max(10, f->width * 2);
    r = rc;
    r.top = r.bottom - 1;
    FillRect(hdc, &r, line);
    SetBkMode(hdc, TRANSPARENT);
    for (i = 0; i < TB_NTOPIC; i++) {
        SIZE sz;

        GetTextExtentPoint32A(hdc, tb_topics[i].name,
                              (int) strlen(tb_topics[i].name), &sz);
        tb_x[i] = x;
        SetRect(&r, x, 2, x + sz.cx + 2 * pad, rc.bottom - 3);
        if (i == tb_open || i == tb_hot)
            FillRect(hdc, &r, hot);
        if (i == tb_open) { /* a gold line under the open topic */
            RECT u = r;
            HBRUSH g = CreateSolidBrush(TH_ACCENT);

            u.top = u.bottom - 2;
            FillRect(hdc, &u, g);
            DeleteObject(g);
        }
        SetTextColor(hdc, (i == tb_open || i == tb_hot) ? TH_TEXT
                                                        : TH_TEXT_DIM);
        DrawTextA(hdc, tb_topics[i].name, -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        x = r.right + 2;
    }
    tb_x[TB_NTOPIC] = x;
    if (iflags.perm_invent) {
        /* the inventory toggle, at the right end */
        const char *lab = mswin_inven_hidden ? "Show inventory"
                                             : "Hide inventory";
        SIZE sz;

        GetTextExtentPoint32A(hdc, lab, (int) strlen(lab), &sz);
        SetRect(&tb_inv, rc.right - sz.cx - 2 * pad - 8, 2, rc.right - 8,
                rc.bottom - 3);
        if (tb_hot == TB_NTOPIC)
            FillRect(hdc, &tb_inv, hot);
        SetTextColor(hdc, tb_hot == TB_NTOPIC ? TH_ACCENT : TH_TEXT_DIM);
        DrawTextA(hdc, lab, -1, &tb_inv,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else {
        SetRectEmpty(&tb_inv);
    }
    if (*tb_toast) {
        RECT t = rc;

        t.right = (tb_inv.left > 0 ? tb_inv.left : rc.right) - 16;
        t.left = tb_x[TB_NTOPIC] + 16;
        SetTextColor(hdc, TH_ACCENT);
        DrawTextA(hdc, tb_toast, -1, &t,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    SelectObject(hdc, of);
    DeleteObject(bg);
    DeleteObject(line);
    DeleteObject(hot);
    EndPaint(hWnd, &ps);
}

static int
tb_hit(int x)
{
    int i;

    if (x >= tb_inv.left && x < tb_inv.right)
        return TB_NTOPIC; /* the inventory toggle */
    for (i = 0; i < TB_NTOPIC; i++)
        if (x >= tb_x[i] && x < tb_x[i + 1])
            return i;
    return -1;
}

static void
tb_open_topic(HWND hWnd, int t)
{
    const struct tb_topic *tp = &tb_topics[t];
    HMENU pop = CreatePopupMenu();
    MENUINFO mi;
    POINT pt;
    int i, cmd;
    static HBRUSH menubg;

    for (i = 0; i < tp->n; i++)
        AppendMenuA(pop,
                    MF_OWNERDRAW
                        | (tp->items[i].kind == TB_SEP ? MF_DISABLED : 0),
                    1000 + i, (LPCSTR) &tp->items[i]);
    if (!menubg)
        menubg = CreateSolidBrush(TH_BG_PANEL);
    ZeroMemory(&mi, sizeof mi);
    mi.cbSize = sizeof mi;
    mi.fMask = MIM_BACKGROUND;
    mi.hbrBack = menubg;
    SetMenuInfo(pop, &mi);

    tb_open = t;
    InvalidateRect(hWnd, NULL, FALSE);
    UpdateWindow(hWnd);
    pt.x = tb_x[t];
    pt.y = mswin_topbar_height() - 1;
    ClientToScreen(hWnd, &pt);
    cmd = TrackPopupMenuEx(pop, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN
                                    | TPM_LEFTBUTTON,
                           pt.x, pt.y, hWnd, NULL);
    DestroyMenu(pop);
    tb_open = -1;
    InvalidateRect(hWnd, NULL, FALSE);
    if (cmd >= 1000 && cmd < 1000 + tp->n)
        tb_run(&tp->items[cmd - 1000]);
    else
        SetFocus(GetNHApp()->hMainWnd);
}

static LRESULT CALLBACK
tb_proc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_PAINT:
        tb_paint(hWnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE: {
        int t = tb_hit(GET_X_LPARAM(lParam));

        if (t != tb_hot) {
            TRACKMOUSEEVENT tme;

            tb_hot = t;
            InvalidateRect(hWnd, NULL, FALSE);
            tme.cbSize = sizeof tme;
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hWnd;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        tb_hot = -1;
        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    case WM_TIMER: /* the passing note has had its time */
        KillTimer(hWnd, 1);
        tb_toast[0] = '\0';
        InvalidateRect(hWnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        int t = tb_hit(GET_X_LPARAM(lParam));

        if (t == TB_NTOPIC) {
            mswin_toggle_inven_panel();
            SetFocus(GetNHApp()->hMainWnd);
        } else if (t >= 0)
            tb_open_topic(hWnd, t);
        return 0;
    }
    case WM_MEASUREITEM: {
        LPMEASUREITEMSTRUCT mis = (LPMEASUREITEMSTRUCT) lParam;
        const struct tb_item *it = (const struct tb_item *) mis->itemData;
        HDC hdc = GetDC(hWnd);
        cached_font *f = mswin_get_font(NHW_MENU, ATR_NONE, hdc, FALSE);
        HGDIOBJ of = SelectObject(hdc, f->hFont);
        SIZE a = { 0, 0 }, b = { 0, 0 };

        if (it && it->kind == TB_SEP) {
            mis->itemHeight = max(5, f->height / 3);
            mis->itemWidth = 40;
        } else if (it) {
            GetTextExtentPoint32A(hdc, it->label, (int) strlen(it->label), &a);
            GetTextExtentPoint32A(hdc, it->hint, (int) strlen(it->hint), &b);
            mis->itemHeight = f->height + f->height / 2;
            mis->itemWidth = a.cx + b.cx + 4 * f->width + 40;
        }
        SelectObject(hdc, of);
        ReleaseDC(hWnd, hdc);
        return TRUE;
    }
    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT dis = (LPDRAWITEMSTRUCT) lParam;
        const struct tb_item *it = (const struct tb_item *) dis->itemData;
        cached_font *f = mswin_get_font(NHW_MENU, ATR_NONE, dis->hDC, FALSE);
        HGDIOBJ of = SelectObject(dis->hDC, f->hFont);
        boolean sel = (dis->itemState & ODS_SELECTED) != 0;
        HBRUSH bg = CreateSolidBrush(sel ? TH_BG_HEADER : TH_BG_PANEL);
        RECT r = dis->rcItem;

        FillRect(dis->hDC, &r, bg);
        DeleteObject(bg);
        if (it && it->kind == TB_SEP) {
            HBRUSH line = CreateSolidBrush(TH_SEPARATOR);

            r.left += 10, r.right -= 10;
            r.top = (r.top + r.bottom) / 2;
            r.bottom = r.top + 1;
            FillRect(dis->hDC, &r, line);
            DeleteObject(line);
        } else if (it) {
            SetBkMode(dis->hDC, TRANSPARENT);
            if (sel) { /* a gold mark on the chosen line */
                RECT m = r;
                HBRUSH g = CreateSolidBrush(TH_ACCENT);

                m.right = m.left + 3;
                FillRect(dis->hDC, &m, g);
                DeleteObject(g);
            }
            r.left += 16, r.right -= 16;
            SetTextColor(dis->hDC, TH_TEXT);
            DrawTextA(dis->hDC, it->label, -1, &r,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SetTextColor(dis->hDC, sel ? TH_ACCENT : TH_TEXT_DIM);
            DrawTextA(dis->hDC,
                      (it->kind == TB_BARSTYLE
                       && it->arg == iflags.fx_bar_style) ? "in use"
                      : (it->kind == TB_MSGPOS
                         && it->arg == iflags.fx_msg_pos)
                          ? "in use"
                      : (it->kind == TB_TILES
                         && (it->arg == 0)
                                == (GetNHApp()->bmpMapTiles
                                    == GetNHApp()->bmpTiles))
                          ? "in use"
                      : (it->kind == TB_SHADE
                         && ((it->arg == 4 && !iflags.fx_lighting)
                             || (it->arg < 4 && iflags.fx_lighting
                                 && it->arg == iflags.fx_shade)))
                          ? "in use"
                      : (it->kind == TB_BARBORDER)
                          ? (iflags.fx_bar_border ? "on" : "off")
                      : (it->kind == TB_MISSILES)
                          ? (iflags.fx_turn_missiles ? "on" : "off")
                      : (it->kind == TB_UPDAUTO)
                          ? (iflags.fx_check_updates ? "on" : "off")
                      : (it->kind == TB_LOWHP)
                          ? (iflags.fx_low_hp_pulse ? "on" : "off")
                          : it->hint,
                      -1, &r,
                      DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        SelectObject(dis->hDC, of);
        return TRUE;
    }
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}

/* a dark title bar (Windows 10 1809 and later), if the system has it */
static void
tb_dark_titlebar(HWND hWnd)
{
    typedef HRESULT(WINAPI * dwmset_fn)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    dwmset_fn fn;
    BOOL on = TRUE;

    if (!dwm)
        return;
    fn = (dwmset_fn) (void *) GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (fn && FAILED(fn(hWnd, 20, &on, sizeof on)))
        (void) fn(hWnd, 19, &on, sizeof on); /* older Windows 10 */
    SetWindowPos(hWnd, NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    /* Windows 10 only repaints the caption in its new colours when the
       window's activation changes; the window is already showing, and
       the title screen inside it never moves activation away and back,
       so flip it once here */
    {
        BOOL active = (GetActiveWindow() == hWnd);

        SendMessage(hWnd, WM_NCACTIVATE, !active, 0);
        SendMessage(hWnd, WM_NCACTIVATE, active, 0);
    }
}

/* with the theme: drop the Win32 menu for the topic bar */
void
mswin_topbar_init(HWND main)
{
    WNDCLASS wc;
    RECT rc;

    if (!iflags.fx_theme || tb_hwnd)
        return;
    tb_dark_titlebar(main);
    SetWindowTextA(main, "NetHack Modern for Windows");
    ZeroMemory(&wc, sizeof wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = tb_proc;
    wc.hInstance = GetNHApp()->hApp;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = TEXT("MSNHTopBar");
    RegisterClass(&wc);
    SetMenu(main, NULL);
    GetClientRect(main, &rc);
    tb_hwnd = CreateWindow(TEXT("MSNHTopBar"), NULL,
                           WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0,
                           rc.right, 24, main, NULL, GetNHApp()->hApp, NULL);
    tb_hwnd_ref = tb_hwnd;
    /* (sized by the window layout, once the fonts are known) */
}
