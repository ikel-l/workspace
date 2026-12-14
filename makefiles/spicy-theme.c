#include "config.h"

#include "spicy-theme.h"

#include <math.h>
#include <string.h>

#ifdef G_OS_WIN32
#include <windows.h>
#include <gdk/gdkwin32.h>
#endif

#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#endif

#ifdef SPICY_HAVE_FONTCONFIG
#include <fontconfig/fontconfig.h>
#endif

#ifdef SPICY_HAVE_CORETEXT
#define __ASSERT_MACROS_DEFINE_VERSIONS_WITHOUT_UNDERSCORES 0
#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CoreText.h>
#endif

#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <limits.h>
#include <stdlib.h>
#endif

static const gchar spicy_theme_css[] =
    ".gvs-panel {"
    "  background-color: #1e293b;"
    "  background-image: none;"
    "  border: 1px solid #334155;"
    "  border-top-width: 0;"
    "  border-radius: 0 0 13px 13px;"
    "  box-shadow: 0 6px 16px rgba(0, 0, 0, 0.30), 0 1px 3px rgba(0, 0, 0, 0.25);"
    "  padding: 8px 10px;"
    "}"

    ".gvs-panel button {"
    "  font-family: Montserrat, 'Segoe UI', Cantarell, sans-serif;"
    "  font-weight: 600;"
    "  font-size: 13px;"
    "  color: #f1f5f9;"
    "  background-color: transparent;"
    "  background-image: none;"
    "  border: 1px solid transparent;"
    "  border-radius: 9px;"
    "  box-shadow: none;"
    "  text-shadow: none;"
    "  -gtk-icon-shadow: none;"
    "  outline-color: rgba(47, 178, 214, 0.6);"
    "  padding: 6px 12px 6px 10px;"
    "  min-height: 22px;"
    "  transition: background-color 120ms ease-out, border-color 120ms ease-out;"
    "}"
    ".gvs-panel button:hover {"
    "  background-color: #273449;"
    "  border-color: #334155;"
    "}"
    ".gvs-panel button:active,"
    ".gvs-panel button.gvs-open {"
    "  background-color: #334155;"
    "  border-color: #475569;"
    "}"
    ".gvs-panel button .gvs-chevron {"
    "  color: #94a3b8;"
    "}"

    ".gvs-panel button.gvs-danger {"
    "  color: #f87171;"
    "  background-color: rgba(248, 113, 113, 0.10);"
    "  border-color: rgba(248, 113, 113, 0.22);"
    "}"
    ".gvs-panel button.gvs-danger:hover {"
    "  color: #fca5a5;"
    "  background-color: rgba(248, 113, 113, 0.20);"
    "  border-color: rgba(248, 113, 113, 0.40);"
    "}"
    ".gvs-panel button.gvs-danger:active {"
    "  background-color: rgba(248, 113, 113, 0.30);"
    "}"

    ".gvs-panel button.gvs-warning {"
    "  color: #fb923c;"
    "  background-color: rgba(251, 146, 60, 0.12);"
    "  border-color: rgba(251, 146, 60, 0.28);"
    "}"
    ".gvs-panel button.gvs-warning:hover {"
    "  color: #fdba74;"
    "  background-color: rgba(251, 146, 60, 0.22);"
    "  border-color: rgba(251, 146, 60, 0.45);"
    "}"
    ".gvs-panel button.gvs-warning:active {"
    "  background-color: rgba(251, 146, 60, 0.32);"
    "}"

    ".gvs-separator {"
    "  background-color: #334155;"
    "  background-image: none;"
    "  min-width: 1px;"
    "  margin: 6px 6px;"
    "}"

    ".gvs-grip {"
    "  background-color: rgba(241, 245, 249, 0.80);"
    "  border-radius: 0 0 4px 4px;"
    "  box-shadow: 0 1px 3px rgba(0, 0, 0, 0.45);"
    "  min-width: 48px;"
    "  min-height: 4px;"
    "}"

    ".gvs-dialog,"
    ".gvs-dialog decoration {"
    "  background-color: transparent;"
    "  background-image: none;"
    "  border: none;"
    "  box-shadow: none;"
    "  margin: 0;"
    "  padding: 0;"
    "}"
    ".gvs-dialog.gvs-square {"
    "  background-color: #1e293b;"
    "}"
    ".gvs-card {"
    "  font-family: Montserrat, 'Segoe UI', Cantarell, sans-serif;"
    "  font-weight: 500;"
    "  font-size: 13px;"
    "  color: #f1f5f9;"
    "  background-color: #1e293b;"
    "  background-image: none;"
    "  border: 1px solid #334155;"
    "  border-radius: 13px;"
    "  box-shadow: 0 8px 24px rgba(0, 0, 0, 0.35), 0 1px 3px rgba(0, 0, 0, 0.25);"
    "  margin: 18px;"
    "}"
    ".gvs-square .gvs-card {"
    "  border-radius: 0;"
    "  box-shadow: none;"
    "  margin: 0;"
    "}"
    ".gvs-card label {"
    "  color: #f1f5f9;"
    "  text-shadow: none;"
    "}"
    ".gvs-card .gvs-card-title {"
    "  font-weight: 600;"
    "  font-size: 15px;"
    "}"
    ".gvs-card .gvs-card-subtitle {"
    "  color: #94a3b8;"
    "  font-size: 12px;"
    "}"
    ".gvs-tile {"
    "  color: #2fb2d6;"
    "  background-color: #10384e;"
    "  border-radius: 9px;"
    "  min-width: 36px;"
    "  min-height: 36px;"
    "}"
    ".gvs-hline {"
    "  background-color: #334155;"
    "  background-image: none;"
    "  min-height: 1px;"
    "  margin: 0;"
    "}"
    ".gvs-card button {"
    "  font-family: Montserrat, 'Segoe UI', Cantarell, sans-serif;"
    "  font-weight: 500;"
    "  font-size: 13px;"
    "  color: #f1f5f9;"
    "  background-color: #273449;"
    "  background-image: none;"
    "  border: 1px solid #334155;"
    "  border-radius: 9px;"
    "  box-shadow: none;"
    "  text-shadow: none;"
    "  -gtk-icon-shadow: none;"
    "  outline-color: rgba(47, 178, 214, 0.6);"
    "  padding: 6px 16px;"
    "  min-height: 22px;"
    "}"
    ".gvs-card button:hover {"
    "  background-color: #334155;"
    "  border-color: #475569;"
    "}"
    ".gvs-card button:active {"
    "  background-color: #3b4a61;"
    "}"
    ".gvs-card button.gvs-icon-button {"
    "  color: #94a3b8;"
    "  background-color: transparent;"
    "  border-color: transparent;"
    "  padding: 4px;"
    "  min-width: 22px;"
    "}"
    ".gvs-card button.gvs-icon-button:hover {"
    "  color: #f1f5f9;"
    "  background-color: #273449;"
    "}"
    ".gvs-usb-list {"
    "  padding: 8px;"
    "}"
    ".gvs-usb-list checkbutton {"
    "  font-size: 14px;"
    "  color: #f1f5f9;"
    "  background-color: transparent;"
    "  border-radius: 9px;"
    "  padding: 9px 10px 9px 12px;"
    "  outline-color: rgba(47, 178, 214, 0.6);"
    "}"
    ".gvs-usb-list checkbutton label {"
    "  margin: 0;"
    "  padding: 0;"
    "}"
    ".gvs-usb-list checkbutton:hover {"
    "  background-color: #273449;"
    "}"
    ".gvs-usb-list checkbutton:disabled label {"
    "  color: #64748b;"
    "}"

    ".gvs-usb-list checkbutton check {"
    "  -gtk-icon-source: none;"
    "  min-width: 40px;"
    "  min-height: 22px;"
    "  margin: 0 0 0 12px;"
    "  border: none;"
    "  border-radius: 11px;"
    "  box-shadow: none;"
    "  background-color: #475569;"
    "  background-image: radial-gradient(circle closest-side, #cbd5e1 72%, transparent 80%);"
    "  background-size: 22px 22px;"
    "  background-repeat: no-repeat;"
    "  background-position: left center;"
    "  transition: background-color 120ms ease-out;"
    "}"
    ".gvs-usb-list checkbutton check:checked {"
    "  background-color: #2fb2d6;"
    "  background-image: radial-gradient(circle closest-side, #ffffff 72%, transparent 80%);"
    "  background-position: right center;"
    "}"
    ".gvs-usb-list checkbutton check:disabled {"
    "  background-color: #334155;"
    "  background-image: radial-gradient(circle closest-side, #64748b 72%, transparent 80%);"
    "}"
    ".gvs-usb-list checkbutton check:checked:disabled {"
    "  background-color: rgba(47, 178, 214, 0.40);"
    "  background-image: radial-gradient(circle closest-side, #cbd5e1 72%, transparent 80%);"
    "}"
    ".gvs-usb-list infobar,"
    ".gvs-usb-list infobar > revealer > box {"
    "  background-color: #273449;"
    "  background-image: none;"
    "  border: none;"
    "  border-radius: 9px;"
    "  box-shadow: none;"
    "  color: #94a3b8;"
    "}"
    ".gvs-usb-list infobar {"
    "  margin: 2px 2px 6px 2px;"
    "}"
    ".gvs-usb-list infobar label {"
    "  color: #94a3b8;"
    "  font-size: 12px;"
    "}"
    ".gvs-usb-list infobar image {"
    "  color: #fbbf24;"
    "}"
    ".gvs-usb-list infobar .gvs-icon-warning {"
    "  color: #fbbf24;"
    "}"
    ".gvs-usb-list infobar .gvs-icon-info {"
    "  color: #2fb2d6;"
    "}"
    ".gvs-usb-list .gvs-row-status {"
    "  font-size: 11px;"
    "  color: #94a3b8;"
    "}"
    ".gvs-usb-list checkbutton.gvs-state-connected .gvs-row-status {"
    "  color: #34d399;"
    "}"
    ".gvs-usb-list checkbutton.gvs-state-connecting .gvs-row-status,"
    ".gvs-usb-list checkbutton.gvs-state-connecting spinner {"
    "  color: #2fb2d6;"
    "}"
    ".gvs-usb-list checkbutton.gvs-state-connecting:disabled label.gvs-row-name {"
    "  color: #f1f5f9;"
    "}"
    ".gvs-usb-list checkbutton.gvs-state-error .gvs-row-status {"
    "  color: #f87171;"
    "}"
    ".gvs-usb-list checkbutton.gvs-state-error check {"
    "  box-shadow: inset 0 0 0 1px rgba(248, 113, 113, 0.8);"
    "}"
    ".gvs-usb-list checkbutton.gvs-state-unavailable .gvs-row-status {"
    "  color: #64748b;"
    "}"
    ".gvs-usb-list checkbutton,"
    ".gvs-card button {"
    "  outline-style: solid;"
    "  outline-width: 2px;"
    "  outline-offset: -2px;"
    "  outline-color: rgba(47, 178, 214, 0.75);"
    "  -gtk-outline-radius: 9px;"
    "}"
    ".gvs-card .gvs-empty-title {"
    "  font-weight: 600;"
    "  font-size: 14px;"
    "}"
    ".gvs-tile.gvs-tile-muted {"
    "  color: #94a3b8;"
    "  background-color: #273449;"
    "  min-width: 44px;"
    "  min-height: 44px;"
    "  border-radius: 12px;"
    "}"
    ".gvs-tile.gvs-tile-danger {"
    "  color: #f87171;"
    "  background-color: rgba(248, 113, 113, 0.14);"
    "}"
    ".gvs-card .gvs-card-text {"
    "  color: #cbd5e1;"
    "  font-size: 13px;"
    "}"

    ".gvs-panel.gvs-topbar {"
    "  border-radius: 0;"
    "  border-width: 0 0 1px 0;"
    "  box-shadow: none;"
    "  padding: 6px 8px;"
    "}"
    ".gvs-panel button.gvs-accent {"
    "  color: #2fb2d6;"
    "  background-color: rgba(47, 178, 214, 0.12);"
    "  border-color: rgba(47, 178, 214, 0.28);"
    "}"
    ".gvs-panel button.gvs-accent:hover {"
    "  color: #67cbe6;"
    "  background-color: rgba(47, 178, 214, 0.22);"
    "  border-color: rgba(47, 178, 214, 0.45);"
    "}"
    ".gvs-panel button:disabled,"
    ".gvs-panel button:disabled label {"
    "  color: #475569;"
    "}"
    ".gvs-topbar .gvs-separator {"
    "  margin: 5px 4px;"
    "}"
    ".gvs-statusbar {"
    "  font-family: Montserrat, 'Segoe UI', Cantarell, sans-serif;"
    "  font-weight: 500;"
    "  font-size: 12px;"
    "  color: #94a3b8;"
    "  background-color: #1e293b;"
    "  background-image: none;"
    "  border-top: 1px solid #334155;"
    "  padding: 4px 12px;"
    "}"
    ".gvs-statusbar label {"
    "  color: #94a3b8;"
    "  text-shadow: none;"
    "}"
    ".gvs-statusbar label.gvs-badge {"
    "  font-size: 11px;"
    "  font-weight: 600;"
    "  color: #2fb2d6;"
    "  background-color: #10384e;"
    "  border-radius: 6px;"
    "  padding: 1px 8px;"
    "}"

    ".gvs-card .gvs-field-label {"
    "  color: #94a3b8;"
    "  font-size: 12px;"
    "}"
    ".gvs-card spinbutton {"
    "  font-family: Montserrat, 'Segoe UI', Cantarell, sans-serif;"
    "  font-weight: 500;"
    "  font-size: 13px;"
    "  color: #f1f5f9;"
    "  background-color: #0f172a;"
    "  background-image: none;"
    "  border: 1px solid #334155;"
    "  border-radius: 9px;"
    "  box-shadow: none;"
    "}"
    ".gvs-card spinbutton:focus {"
    "  border-color: #2fb2d6;"
    "}"
    ".gvs-card spinbutton entry {"
    "  color: #f1f5f9;"
    "  caret-color: #2fb2d6;"
    "  background-color: transparent;"
    "  background-image: none;"
    "  border: none;"
    "  box-shadow: none;"
    "  min-height: 30px;"
    "  padding: 0 10px;"
    "}"
    ".gvs-card spinbutton entry selection {"
    "  color: #f1f5f9;"
    "  background-color: rgba(47, 178, 214, 0.45);"
    "}"
    ".gvs-card spinbutton button {"
    "  color: #94a3b8;"
    "  background-color: transparent;"
    "  border: none;"
    "  border-left: 1px solid #334155;"
    "  border-radius: 0;"
    "  padding: 0 8px;"
    "  min-width: 16px;"
    "  min-height: 16px;"
    "  outline-style: none;"
    "}"
    ".gvs-card spinbutton button:last-child {"
    "  border-radius: 0 8px 8px 0;"
    "}"
    ".gvs-card spinbutton button:hover {"
    "  color: #f1f5f9;"
    "  background-color: #273449;"
    "}"
    ".gvs-card spinbutton button:disabled {"
    "  color: #475569;"
    "}"
    ".gvs-card button.gvs-chip {"
    "  font-size: 12px;"
    "  color: #cbd5e1;"
    "  background-color: transparent;"
    "  border-color: #334155;"
    "  padding: 3px 10px;"
    "  min-height: 18px;"
    "}"
    ".gvs-card button.gvs-chip:hover {"
    "  color: #f1f5f9;"
    "  background-color: #273449;"
    "}"
    ".gvs-card button.gvs-primary {"
    "  font-weight: 600;"
    "  color: #0f172a;"
    "  background-color: #2fb2d6;"
    "  border-color: #2fb2d6;"
    "}"
    ".gvs-card button.gvs-primary:hover {"
    "  background-color: #4cc3e3;"
    "  border-color: #4cc3e3;"
    "}"
    ".gvs-card button.gvs-primary:active {"
    "  background-color: #2696b5;"
    "}"
    ".gvs-card button.gvs-primary label {"
    "  color: #0f172a;"
    "}"

    "window.gvs-window {"
    "  background-color: #0f172a;"
    "}"
    "window.gvs-window.solid-csd decoration,"
    "window.gvs-window.solid-csd decoration:backdrop {"
    "  background-color: #334155;"
    "  border-color: #334155;"
    "  box-shadow: inset 0 0 0 3px #0f172a;"
    "}"
    "headerbar.gvs-titlebar {"
    "  font-family: Montserrat, 'Segoe UI', Cantarell, sans-serif;"
    "  background-color: #0f172a;"
    "  background-image: none;"
    "  border: none;"
    "  border-bottom: 1px solid #334155;"
    "  box-shadow: none;"
    "  min-height: 34px;"
    "  padding: 0 6px;"
    "}"
    "headerbar.gvs-titlebar:backdrop {"
    "  background-color: #0f172a;"
    "  background-image: none;"
    "}"
    "headerbar.gvs-titlebar .title {"
    "  font-weight: 600;"
    "  font-size: 13px;"
    "  color: #f1f5f9;"
    "  text-shadow: none;"
    "}"
    "headerbar.gvs-titlebar:backdrop .title {"
    "  color: #94a3b8;"
    "}"
    "headerbar.gvs-titlebar button.titlebutton {"
    "  color: #94a3b8;"
    "  background-color: transparent;"
    "  background-image: none;"
    "  border: none;"
    "  border-radius: 7px;"
    "  box-shadow: none;"
    "  text-shadow: none;"
    "  -gtk-icon-shadow: none;"
    "  min-width: 24px;"
    "  min-height: 24px;"
    "  padding: 2px;"
    "  margin: 0 1px;"
    "}"
    "headerbar.gvs-titlebar button.titlebutton:hover {"
    "  color: #f1f5f9;"
    "  background-color: #273449;"
    "}"
    "headerbar.gvs-titlebar button.titlebutton:active {"
    "  background-color: #334155;"
    "}"
    "headerbar.gvs-titlebar button.titlebutton.close:hover {"
    "  color: #f87171;"
    "  background-color: rgba(248, 113, 113, 0.18);"
    "}"
    "headerbar.gvs-titlebar button.titlebutton:backdrop {"
    "  color: #64748b;"
    "}"

    "window.gvs-menu-window,"
    "window.gvs-menu-window decoration {"
    "  background-color: #1e293b;"
    "  box-shadow: none;"
    "  border-radius: 0;"
    "}"
    "menu.gvs-menu {"
    "  font-family: Montserrat, 'Segoe UI', Cantarell, sans-serif;"
    "  font-weight: 600;"
    "  font-size: 13px;"
    "  color: #f1f5f9;"
    "  background-color: #1e293b;"
    "  background-image: none;"
    "  border: 1px solid #334155;"
    "  padding: 6px;"
    "}"
    "menu.gvs-menu.gvs-rounded {"
    "  border-radius: 13px;"
    "}"
    "menu.gvs-menu menuitem {"
    "  color: #f1f5f9;"
    "  background-color: transparent;"
    "  background-image: none;"
    "  border-radius: 9px;"
    "  padding: 7px 12px;"
    "  min-height: 20px;"
    "  text-shadow: none;"
    "}"
    "menu.gvs-menu menuitem,"
    "menu.gvs-menu menuitem label,"
    "menu.gvs-menu menuitem accelerator {"
    "  font-weight: 600;"
    "}"
    "menu.gvs-menu menuitem:hover {"
    "  color: #f1f5f9;"
    "  background-color: #273449;"
    "}"
    "menu.gvs-menu menuitem:disabled,"
    "menu.gvs-menu menuitem:disabled label {"
    "  color: #475569;"
    "}"
    "menu.gvs-menu menuitem arrow {"
    "  color: #94a3b8;"
    "  min-width: 16px;"
    "  min-height: 16px;"
    "}"
    "menu.gvs-menu separator {"
    "  background-color: #334155;"
    "  min-height: 1px;"
    "  margin: 5px 6px;"
    "}"
    "menu.gvs-menu menuitem check,"
    "menu.gvs-menu menuitem radio {"
    "  color: transparent;"
    "  background-color: #273449;"
    "  background-image: none;"
    "  border: 1px solid #475569;"
    "  box-shadow: none;"
    "  -gtk-icon-shadow: none;"
    "  min-width: 14px;"
    "  min-height: 14px;"
    "  margin: 0 10px 0 0;"
    "  border-radius: 5px;"
    "}"
    "menu.gvs-menu menuitem radio {"
    "  border-radius: 100%;"
    "}"
    "menu.gvs-menu menuitem check:checked,"
    "menu.gvs-menu menuitem radio:checked {"
    "  color: #0f172a;"
    "  background-color: #2fb2d6;"
    "  border-color: #2fb2d6;"
    "}"
    "menu.gvs-menu menuitem check:disabled,"
    "menu.gvs-menu menuitem radio:disabled {"
    "  background-color: transparent;"
    "  border-color: #334155;"
    "}"
    "menu.gvs-menu menuitem check:checked:disabled,"
    "menu.gvs-menu menuitem radio:checked:disabled {"
    "  color: #94a3b8;"
    "  background-color: #334155;"
    "}";


#define SPICY_FONTS_SUBDIR "gorizont-spicy" G_DIR_SEPARATOR_S "fonts"

static const gchar *const spicy_font_files[] = {
    "Montserrat-Medium.ttf",
    "Montserrat-SemiBold.ttf",
};

static gboolean spicy_theme_add_font(const gchar *path)
{
#if defined(G_OS_WIN32)
    gunichar2 *wide = g_utf8_to_utf16(path, -1, NULL, NULL, NULL);
    gboolean added = wide != NULL && AddFontResourceExW(wide, FR_PRIVATE, 0) > 0;
    g_free(wide);
    return added;
#elif defined(SPICY_HAVE_CORETEXT)
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path,
                                                           (CFIndex)strlen(path), false);
    CFErrorRef error = NULL;
    gboolean added = FALSE;

    if (url == NULL)
        return FALSE;
    added = CTFontManagerRegisterFontsForURL(url, kCTFontManagerScopeProcess, &error) ? TRUE : FALSE;
    if (error)
        CFRelease(error);
    CFRelease(url);
    return added;
#elif defined(SPICY_HAVE_FONTCONFIG)
    return FcConfigAppFontAddFile(FcConfigGetCurrent(), (const FcChar8 *)path);
#else
    (void)path;
    return FALSE;
#endif
}

static gchar *spicy_theme_exe_dir(void)
{
#if defined(G_OS_WIN32)
    wchar_t buffer[MAX_PATH];
    DWORD length = GetModuleFileNameW(NULL, buffer, G_N_ELEMENTS(buffer));
    if (length == 0 || length >= G_N_ELEMENTS(buffer))
        return NULL;
    gchar *exe = g_utf16_to_utf8(buffer, length, NULL, NULL, NULL);
    gchar *dir = exe ? g_path_get_dirname(exe) : NULL;
    g_free(exe);
    return dir;
#elif defined(__APPLE__)
    char raw[PATH_MAX], real[PATH_MAX];
    uint32_t size = sizeof(raw);
    if (_NSGetExecutablePath(raw, &size) != 0 || realpath(raw, real) == NULL)
        return NULL;
    return g_path_get_dirname(real);
#elif defined(__linux__)
    gchar *exe = g_file_read_link("/proc/self/exe", NULL);
    gchar *dir = exe ? g_path_get_dirname(exe) : NULL;
    g_free(exe);
    return dir;
#else
    return NULL;
#endif
}

void spicy_theme_load_fonts(void)
{
    static gboolean loaded = FALSE;
    GPtrArray *dirs;
    gchar *exe_dir;
    guint i, j;

    if (loaded)
        return;
    loaded = TRUE;

    dirs = g_ptr_array_new_with_free_func(g_free);

    if (g_getenv("GORIZONT_SPICY_FONTS_DIR"))
        g_ptr_array_add(dirs, g_strdup(g_getenv("GORIZONT_SPICY_FONTS_DIR")));

    exe_dir = spicy_theme_exe_dir();
    if (exe_dir) {
        g_ptr_array_add(dirs, g_build_filename(exe_dir, "..", "share", SPICY_FONTS_SUBDIR, NULL));
        g_ptr_array_add(dirs, g_build_filename(exe_dir, "fonts", NULL));
#ifdef __APPLE__
        g_ptr_array_add(dirs, g_build_filename(exe_dir, "..", "Resources", "spice", "share",
                                               SPICY_FONTS_SUBDIR, NULL));
#endif
        g_free(exe_dir);
    }

#ifdef SPICY_FONTS_DIR
    g_ptr_array_add(dirs, g_strdup(SPICY_FONTS_DIR));
#endif

    for (i = 0; i < dirs->len; i++) {
        const gchar *dir = g_ptr_array_index(dirs, i);
        gboolean found = FALSE;

        for (j = 0; j < G_N_ELEMENTS(spicy_font_files); j++) {
            gchar *path = g_build_filename(dir, spicy_font_files[j], NULL);
            if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) {
                found = TRUE;
                if (!spicy_theme_add_font(path))
                    g_debug("spicy: could not load the font %s", path);
            }
            g_free(path);
        }
        if (found)
            break;
    }

    g_ptr_array_unref(dirs);
}

void spicy_theme_init(void)
{
    static gboolean inited = FALSE;
    GtkCssProvider *provider;
    GError *error = NULL;

    if (inited)
        return;
    inited = TRUE;

    provider = gtk_css_provider_new();
    if (!gtk_css_provider_load_from_data(provider, spicy_theme_css, -1, &error)) {
        g_warning("spicy: the style of the panel is broken: %s", error->message);
        g_clear_error(&error);
    }
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
                                              GTK_STYLE_PROVIDER(provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
}


#define SPICY_ICON_CHEVRON (-1)
#define SPICY_ICON_SIZE 18

static void spicy_theme_icon_path(cairo_t *cr, gint icon)
{
    switch (icon) {
    case SPICY_ICON_POWER:
        cairo_new_sub_path(cr);
        cairo_arc(cr, 12, 13, 7.5, -G_PI / 2 + 0.75, 3 * G_PI / 2 - 0.75);
        cairo_stroke(cr);
        cairo_move_to(cr, 12, 3);
        cairo_line_to(cr, 12, 11.5);
        cairo_stroke(cr);
        break;

    case SPICY_ICON_EXIT_FULLSCREEN:
        cairo_move_to(cr, 9, 3.5);
        cairo_line_to(cr, 9, 9);
        cairo_line_to(cr, 3.5, 9);
        cairo_move_to(cr, 15, 3.5);
        cairo_line_to(cr, 15, 9);
        cairo_line_to(cr, 20.5, 9);
        cairo_move_to(cr, 3.5, 15);
        cairo_line_to(cr, 9, 15);
        cairo_line_to(cr, 9, 20.5);
        cairo_move_to(cr, 20.5, 15);
        cairo_line_to(cr, 15, 15);
        cairo_line_to(cr, 15, 20.5);
        cairo_stroke(cr);
        break;

    case SPICY_ICON_OPTIONS: {
        static const double rows[3][2] = { { 6.5, 15 }, { 12, 8.5 }, { 17.5, 13.5 } };
        int i;
        for (i = 0; i < 3; i++) {
            double y = rows[i][0], knob = rows[i][1];
            cairo_move_to(cr, 3.5, y);
            cairo_line_to(cr, knob - 2.6, y);
            cairo_move_to(cr, knob + 2.6, y);
            cairo_line_to(cr, 20.5, y);
            cairo_stroke(cr);
            cairo_new_sub_path(cr);
            cairo_arc(cr, knob, y, 2.4, 0, 2 * G_PI);
            cairo_stroke(cr);
        }
        break;
    }

    case SPICY_ICON_INPUT: {
        double x = 2.8, y = 6, w = 18.4, h = 12.5, r = 2.4;
        int i;
        cairo_new_sub_path(cr);
        cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
        cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
        cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
        cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
        cairo_close_path(cr);
        cairo_stroke(cr);
        for (i = 0; i < 4; i++) {
            cairo_move_to(cr, 7 + i * 3.4, 9.6);
            cairo_line_to(cr, 7 + i * 3.4, 9.7);
        }
        for (i = 0; i < 3; i++) {
            cairo_move_to(cr, 8.7 + i * 3.4, 12.4);
            cairo_line_to(cr, 8.7 + i * 3.4, 12.5);
        }
        cairo_stroke(cr);
        cairo_move_to(cr, 8.5, 15.3);
        cairo_line_to(cr, 15.5, 15.3);
        cairo_stroke(cr);
        break;
    }

    case SPICY_ICON_USB:
        cairo_move_to(cr, 12, 19);
        cairo_line_to(cr, 12, 5.5);
        cairo_move_to(cr, 12, 16.5);
        cairo_line_to(cr, 7, 13);
        cairo_line_to(cr, 7, 10.8);
        cairo_move_to(cr, 12, 13.5);
        cairo_line_to(cr, 17, 10.5);
        cairo_line_to(cr, 17, 9);
        cairo_stroke(cr);
        cairo_new_sub_path(cr);
        cairo_arc(cr, 12, 20, 2.3, 0, 2 * G_PI);
        cairo_fill(cr);
        cairo_new_sub_path(cr);
        cairo_arc(cr, 7, 9.2, 1.9, 0, 2 * G_PI);
        cairo_fill(cr);
        cairo_rectangle(cr, 15.3, 5.6, 3.4, 3.4);
        cairo_fill(cr);
        cairo_move_to(cr, 12, 1.8);
        cairo_line_to(cr, 9.3, 6.2);
        cairo_line_to(cr, 14.7, 6.2);
        cairo_close_path(cr);
        cairo_fill(cr);
        break;

    case SPICY_ICON_CLOSE:
        cairo_move_to(cr, 7, 7);
        cairo_line_to(cr, 17, 17);
        cairo_move_to(cr, 7, 17);
        cairo_line_to(cr, 17, 7);
        cairo_stroke(cr);
        break;

    case SPICY_ICON_INFO:
        cairo_new_sub_path(cr);
        cairo_arc(cr, 12, 12, 9, 0, 2 * G_PI);
        cairo_stroke(cr);
        cairo_move_to(cr, 12, 11);
        cairo_line_to(cr, 12, 16.5);
        cairo_stroke(cr);
        cairo_new_sub_path(cr);
        cairo_arc(cr, 12, 7.6, 1.2, 0, 2 * G_PI);
        cairo_fill(cr);
        break;

    case SPICY_ICON_WARNING:
        cairo_move_to(cr, 12, 3.5);
        cairo_line_to(cr, 21, 19.5);
        cairo_line_to(cr, 3, 19.5);
        cairo_close_path(cr);
        cairo_stroke(cr);
        cairo_move_to(cr, 12, 9.5);
        cairo_line_to(cr, 12, 13.8);
        cairo_stroke(cr);
        cairo_new_sub_path(cr);
        cairo_arc(cr, 12, 16.6, 1.15, 0, 2 * G_PI);
        cairo_fill(cr);
        break;

    case SPICY_ICON_FULLSCREEN:
        cairo_move_to(cr, 4, 9);
        cairo_line_to(cr, 4, 4);
        cairo_line_to(cr, 9, 4);
        cairo_move_to(cr, 15, 4);
        cairo_line_to(cr, 20, 4);
        cairo_line_to(cr, 20, 9);
        cairo_move_to(cr, 20, 15);
        cairo_line_to(cr, 20, 20);
        cairo_line_to(cr, 15, 20);
        cairo_move_to(cr, 9, 20);
        cairo_line_to(cr, 4, 20);
        cairo_line_to(cr, 4, 15);
        cairo_stroke(cr);
        break;

    case SPICY_ICON_RESIZE:
        cairo_new_sub_path(cr);
        cairo_rectangle(cr, 3.5, 5, 17, 13);
        cairo_stroke(cr);
        cairo_move_to(cr, 9, 14.5);
        cairo_line_to(cr, 15.5, 8.5);
        cairo_move_to(cr, 11.5, 8.5);
        cairo_line_to(cr, 15.5, 8.5);
        cairo_line_to(cr, 15.5, 12.5);
        cairo_stroke(cr);
        break;

    case SPICY_ICON_VIEW:
        cairo_new_sub_path(cr);
        cairo_rectangle(cr, 3.5, 4.5, 17, 12);
        cairo_stroke(cr);
        cairo_move_to(cr, 8.5, 20);
        cairo_line_to(cr, 15.5, 20);
        cairo_move_to(cr, 12, 16.5);
        cairo_line_to(cr, 12, 20);
        cairo_stroke(cr);
        break;

    case SPICY_ICON_CHEVRON:
        cairo_move_to(cr, 7.5, 10);
        cairo_line_to(cr, 12, 14.5);
        cairo_line_to(cr, 16.5, 10);
        cairo_stroke(cr);
        break;
    }
}

static gboolean spicy_theme_icon_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
    GtkStyleContext *style = gtk_widget_get_style_context(widget);
    gint icon = GPOINTER_TO_INT(data);
    gint width = gtk_widget_get_allocated_width(widget);
    gint height = gtk_widget_get_allocated_height(widget);
    gint size = MIN(width, height);
    GdkRGBA color;

    gtk_style_context_get_color(style, gtk_style_context_get_state(style), &color);

    cairo_save(cr);
    cairo_translate(cr, (width - size) / 2.0, (height - size) / 2.0);
    cairo_scale(cr, size / 24.0, size / 24.0);
    cairo_set_line_width(cr, icon == SPICY_ICON_CHEVRON ? 2.0 : 1.9);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    gdk_cairo_set_source_rgba(cr, &color);
    spicy_theme_icon_path(cr, icon);
    cairo_restore(cr);

    return FALSE;
}

static GtkWidget *spicy_theme_icon_new(gint icon, gint size)
{
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_set_size_request(area, size, size);
    gtk_widget_set_valign(area, GTK_ALIGN_CENTER);
    g_signal_connect(area, "draw", G_CALLBACK(spicy_theme_icon_draw), GINT_TO_POINTER(icon));
    return area;
}

GtkWidget *spicy_theme_button_new(SpicyIcon icon, const gchar *label, gboolean danger,
                                  gboolean opens_menu)
{
    GtkWidget *button = gtk_button_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *text = gtk_label_new(label);

    gtk_box_pack_start(GTK_BOX(box), spicy_theme_icon_new(icon, SPICY_ICON_SIZE), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), text, FALSE, FALSE, 0);

    if (opens_menu) {
        GtkWidget *chevron = spicy_theme_icon_new(SPICY_ICON_CHEVRON, 14);
        gtk_style_context_add_class(gtk_widget_get_style_context(chevron), "gvs-chevron");
        gtk_widget_set_margin_start(chevron, -2);
        gtk_widget_set_margin_end(chevron, -4);
        gtk_box_pack_start(GTK_BOX(box), chevron, FALSE, FALSE, 0);
    }

    gtk_container_add(GTK_CONTAINER(button), box);
    gtk_widget_set_can_focus(button, FALSE);
    gtk_button_set_relief(GTK_BUTTON(button), GTK_RELIEF_NONE);
    if (danger)
        gtk_style_context_add_class(gtk_widget_get_style_context(button), "gvs-danger");
    gtk_widget_show_all(button);

    return button;
}

GtkWidget *spicy_theme_separator_new(void)
{
    GtkWidget *separator = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(separator), "gvs-separator");
    return separator;
}

static GtkWidget *spicy_theme_hline_new(void)
{
    GtkWidget *line = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(line), "gvs-hline");
    return line;
}

GtkWidget *spicy_theme_grip_new(void)
{
    GtkWidget *grip = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(grip), "gvs-grip");
    gtk_widget_set_halign(grip, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(grip, GTK_ALIGN_START);
    return grip;
}

static void spicy_theme_style_one_menu(GtkWidget *menu, gboolean styled)
{
    GtkWidget *toplevel = gtk_widget_get_toplevel(menu);
    GList *items, *l;

    if (styled) {
        gtk_style_context_add_class(gtk_widget_get_style_context(menu), "gvs-menu");
        if (gdk_screen_is_composited(gtk_widget_get_screen(menu)))
            gtk_style_context_add_class(gtk_widget_get_style_context(menu), "gvs-rounded");
        else
            gtk_style_context_remove_class(gtk_widget_get_style_context(menu), "gvs-rounded");
        if (toplevel && toplevel != menu && GTK_IS_WINDOW(toplevel))
            gtk_style_context_add_class(gtk_widget_get_style_context(toplevel), "gvs-menu-window");
    } else {
        gtk_style_context_remove_class(gtk_widget_get_style_context(menu), "gvs-menu");
        gtk_style_context_remove_class(gtk_widget_get_style_context(menu), "gvs-rounded");
        if (toplevel && toplevel != menu && GTK_IS_WINDOW(toplevel))
            gtk_style_context_remove_class(gtk_widget_get_style_context(toplevel), "gvs-menu-window");
    }

    items = gtk_container_get_children(GTK_CONTAINER(menu));
    for (l = items; l != NULL; l = l->next) {
        if (GTK_IS_MENU_ITEM(l->data)) {
            GtkWidget *submenu = gtk_menu_item_get_submenu(GTK_MENU_ITEM(l->data));
            if (submenu && GTK_IS_MENU(submenu))
                spicy_theme_style_one_menu(submenu, styled);
        }
    }
    g_list_free(items);
}

void spicy_theme_style_menu(GtkWidget *menu, gboolean styled)
{
    g_return_if_fail(GTK_IS_MENU(menu));
    spicy_theme_style_one_menu(menu, styled);
}


static gboolean spicy_theme_card_header_pressed(GtkWidget *widget, GdkEventButton *event,
                                                gpointer data G_GNUC_UNUSED)
{
    if (event->type == GDK_BUTTON_PRESS && event->button == GDK_BUTTON_PRIMARY) {
        gtk_window_begin_move_drag(GTK_WINDOW(gtk_widget_get_toplevel(widget)),
                                   event->button, (gint)event->x_root, (gint)event->y_root,
                                   event->time);
        return GDK_EVENT_STOP;
    }
    return GDK_EVENT_PROPAGATE;
}

static void spicy_theme_card_close_clicked(GtkButton *button G_GNUC_UNUSED, gpointer dialog)
{
    gtk_dialog_response(GTK_DIALOG(dialog), GTK_RESPONSE_CLOSE);
}

static GtkWidget *spicy_theme_card_dialog_new(GtkWindow *parent, const gchar *title,
                                              gint icon, const gchar *tile_class, gint width,
                                              GtkWidget **card_out, GtkWidget **subtitle_out)
{
    GtkWidget *dialog, *box, *card, *header, *header_box, *tile, *texts;
    GtkWidget *title_label, *subtitle, *close, *image;
    GdkScreen *screen;
    GdkVisual *visual;

    spicy_theme_init();

    dialog = gtk_dialog_new();
    gtk_window_set_title(GTK_WINDOW(dialog), title);
    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(dialog), parent);
        gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
        gtk_window_set_position(GTK_WINDOW(dialog), GTK_WIN_POS_CENTER_ON_PARENT);
    } else {
        gtk_window_set_position(GTK_WINDOW(dialog), GTK_WIN_POS_CENTER);
    }
    gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
    gtk_window_set_decorated(GTK_WINDOW(dialog), FALSE);
    gtk_window_set_resizable(GTK_WINDOW(dialog), FALSE);
    gtk_window_set_skip_taskbar_hint(GTK_WINDOW(dialog), TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(dialog), "gvs-dialog");

    screen = gtk_widget_get_screen(dialog);
    visual = gdk_screen_get_rgba_visual(screen);
    if (visual != NULL && gdk_screen_is_composited(screen)) {
        gtk_widget_set_visual(dialog, visual);
        gtk_widget_set_app_paintable(dialog, TRUE);
    } else {
        gtk_style_context_add_class(gtk_widget_get_style_context(dialog), "gvs-square");
    }

    box = gtk_bin_get_child(GTK_BIN(dialog));
    gtk_container_set_border_width(GTK_CONTAINER(dialog), 0);
    gtk_container_set_border_width(GTK_CONTAINER(box), 0);
    gtk_box_set_spacing(GTK_BOX(box), 0);
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_widget_set_no_show_all(gtk_dialog_get_action_area(GTK_DIALOG(dialog)), TRUE);
    gtk_widget_hide(gtk_dialog_get_action_area(GTK_DIALOG(dialog)));
    G_GNUC_END_IGNORE_DEPRECATIONS

    card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(card), "gvs-card");
    gtk_widget_set_size_request(card, width, -1);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(dialog))), card,
                       TRUE, TRUE, 0);

    header = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(header), FALSE);
    gtk_widget_add_events(header, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(header, "button-press-event",
                     G_CALLBACK(spicy_theme_card_header_pressed), NULL);
    gtk_box_pack_start(GTK_BOX(card), header, FALSE, FALSE, 0);

    header_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_start(header_box, 16);
    gtk_widget_set_margin_end(header_box, 10);
    gtk_widget_set_margin_top(header_box, 12);
    gtk_widget_set_margin_bottom(header_box, 12);
    gtk_container_add(GTK_CONTAINER(header), header_box);

    tile = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(tile), "gvs-tile");
    if (tile_class)
        gtk_style_context_add_class(gtk_widget_get_style_context(tile), tile_class);
    gtk_widget_set_valign(tile, GTK_ALIGN_CENTER);
    image = spicy_theme_icon_new(icon, 20);
    gtk_widget_set_halign(image, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(tile), image, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(header_box), tile, FALSE, FALSE, 0);

    texts = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(texts, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(header_box), texts, TRUE, TRUE, 0);

    title_label = gtk_label_new(title);
    gtk_style_context_add_class(gtk_widget_get_style_context(title_label), "gvs-card-title");
    gtk_label_set_xalign(GTK_LABEL(title_label), 0.0);
    gtk_label_set_ellipsize(GTK_LABEL(title_label), PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(texts), title_label, FALSE, FALSE, 0);

    subtitle = gtk_label_new(NULL);
    gtk_style_context_add_class(gtk_widget_get_style_context(subtitle), "gvs-card-subtitle");
    gtk_label_set_xalign(GTK_LABEL(subtitle), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(subtitle), 44);
    gtk_box_pack_start(GTK_BOX(texts), subtitle, FALSE, FALSE, 0);

    close = gtk_button_new();
    gtk_container_add(GTK_CONTAINER(close), spicy_theme_icon_new(SPICY_ICON_CLOSE, 18));
    gtk_button_set_relief(GTK_BUTTON(close), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(close, FALSE);
    gtk_widget_set_valign(close, GTK_ALIGN_CENTER);
    gtk_style_context_add_class(gtk_widget_get_style_context(close), "gvs-icon-button");
    g_signal_connect(close, "clicked", G_CALLBACK(spicy_theme_card_close_clicked), dialog);
    gtk_box_pack_end(GTK_BOX(header_box), close, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(card), spicy_theme_hline_new(), FALSE, FALSE, 0);

    *card_out = card;
    *subtitle_out = subtitle;
    return dialog;
}

static GtkWidget *spicy_theme_card_add_footer(GtkWidget *dialog, GtkWidget *card,
                                              const gchar *close_label)
{
    GtkWidget *footer, *button;

    gtk_box_pack_start(GTK_BOX(card), spicy_theme_hline_new(), FALSE, FALSE, 0);

    footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(footer, 16);
    gtk_widget_set_margin_end(footer, 12);
    gtk_widget_set_margin_top(footer, 10);
    gtk_widget_set_margin_bottom(footer, 10);
    gtk_box_pack_start(GTK_BOX(card), footer, FALSE, FALSE, 0);

    button = gtk_button_new_with_mnemonic(close_label);
    gtk_button_set_relief(GTK_BUTTON(button), GTK_RELIEF_NONE);
    g_signal_connect(button, "clicked", G_CALLBACK(spicy_theme_card_close_clicked), dialog);
    gtk_box_pack_end(GTK_BOX(footer), button, FALSE, FALSE, 0);
    gtk_widget_set_can_default(button, TRUE);
    gtk_widget_grab_default(button);
    return button;
}

void spicy_theme_message_run(GtkWindow *parent, const gchar *title, const gchar *message,
                             const gchar *close_label)
{
    GtkWidget *dialog, *card, *subtitle, *text, *button;

    dialog = spicy_theme_card_dialog_new(parent, title, SPICY_ICON_WARNING, "gvs-tile-danger",
                                         400, &card, &subtitle);
    gtk_widget_set_no_show_all(subtitle, TRUE);
    gtk_widget_hide(subtitle);

    text = gtk_label_new(message);
    gtk_style_context_add_class(gtk_widget_get_style_context(text), "gvs-card-text");
    gtk_label_set_xalign(GTK_LABEL(text), 0.0);
    gtk_label_set_line_wrap(GTK_LABEL(text), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(text), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(text), 46);
    gtk_label_set_width_chars(GTK_LABEL(text), 46);
    gtk_label_set_selectable(GTK_LABEL(text), TRUE);
    gtk_widget_set_can_focus(text, FALSE);
    gtk_widget_set_margin_start(text, 16);
    gtk_widget_set_margin_end(text, 16);
    gtk_widget_set_margin_top(text, 14);
    gtk_widget_set_margin_bottom(text, 16);
    gtk_box_pack_start(GTK_BOX(card), text, FALSE, FALSE, 0);

    button = spicy_theme_card_add_footer(dialog, card, close_label);

    gtk_widget_show_all(dialog);
    gtk_widget_grab_focus(button);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}


#define SPICY_FORM_FOOTER "spicy-form-footer"

static void spicy_theme_form_button_clicked(GtkButton *button, gpointer dialog)
{
    gtk_dialog_response(GTK_DIALOG(dialog),
                        GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "spicy-response")));
}

GtkWidget *spicy_theme_form_dialog_new(GtkWindow *parent, SpicyIcon icon, const gchar *title,
                                       const gchar *subtitle, gint width, GtkWidget **body)
{
    GtkWidget *dialog, *card, *sub, *content, *footer;

    dialog = spicy_theme_card_dialog_new(parent, title, icon, NULL, width, &card, &sub);
    if (subtitle) {
        gtk_label_set_text(GTK_LABEL(sub), subtitle);
    } else {
        gtk_widget_set_no_show_all(sub, TRUE);
        gtk_widget_hide(sub);
    }

    content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(content, 16);
    gtk_widget_set_margin_end(content, 16);
    gtk_widget_set_margin_top(content, 14);
    gtk_widget_set_margin_bottom(content, 16);
    gtk_box_pack_start(GTK_BOX(card), content, TRUE, TRUE, 0);

    gtk_box_pack_start(GTK_BOX(card), spicy_theme_hline_new(), FALSE, FALSE, 0);

    footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(footer, GTK_ALIGN_END);
    gtk_widget_set_margin_start(footer, 16);
    gtk_widget_set_margin_end(footer, 12);
    gtk_widget_set_margin_top(footer, 10);
    gtk_widget_set_margin_bottom(footer, 10);
    gtk_box_pack_start(GTK_BOX(card), footer, FALSE, FALSE, 0);
    g_object_set_data(G_OBJECT(dialog), SPICY_FORM_FOOTER, footer);

    *body = content;
    return dialog;
}

GtkWidget *spicy_theme_dialog_add_button(GtkWidget *dialog, const gchar *label, gint response,
                                         gboolean primary)
{
    GtkWidget *footer = g_object_get_data(G_OBJECT(dialog), SPICY_FORM_FOOTER);
    GtkWidget *button;

    g_return_val_if_fail(footer != NULL, NULL);

    button = gtk_button_new_with_mnemonic(label);
    gtk_button_set_relief(GTK_BUTTON(button), GTK_RELIEF_NONE);
    g_object_set_data(G_OBJECT(button), "spicy-response", GINT_TO_POINTER(response));
    g_signal_connect(button, "clicked", G_CALLBACK(spicy_theme_form_button_clicked), dialog);
    gtk_box_pack_start(GTK_BOX(footer), button, FALSE, FALSE, 0);
    if (primary) {
        gtk_style_context_add_class(gtk_widget_get_style_context(button), "gvs-primary");
        gtk_widget_set_can_default(button, TRUE);
        gtk_widget_grab_default(button);
    }
    return button;
}

GtkWidget *spicy_theme_field_label_new(const gchar *text)
{
    GtkWidget *label = gtk_label_new(text);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "gvs-field-label");
    gtk_label_set_xalign(GTK_LABEL(label), 0.0);
    return label;
}

GtkWidget *spicy_theme_chip_new(const gchar *label)
{
    GtkWidget *button = gtk_button_new_with_label(label);
    gtk_button_set_relief(GTK_BUTTON(button), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(button, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(button), "gvs-chip");
    return button;
}

void spicy_theme_style_topbar(GtkWidget *bar)
{
    spicy_theme_init();
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "gvs-panel");
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "gvs-topbar");
}

void spicy_theme_style_statusbar(GtkWidget *bar)
{
    spicy_theme_init();
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "gvs-statusbar");
}

static void spicy_theme_badge_sync(GObject *label, GParamSpec *pspec G_GNUC_UNUSED,
                                   gpointer data G_GNUC_UNUSED)
{
    const gchar *text = gtk_label_get_text(GTK_LABEL(label));
    gtk_widget_set_visible(GTK_WIDGET(label), text != NULL && *text != '\0');
}

GtkWidget *spicy_theme_badge_new(void)
{
    GtkWidget *label = gtk_label_new(NULL);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "gvs-badge");
    gtk_widget_set_valign(label, GTK_ALIGN_CENTER);
    gtk_widget_set_no_show_all(label, TRUE);
    g_signal_connect(label, "notify::label", G_CALLBACK(spicy_theme_badge_sync), NULL);
    return label;
}

#if !defined(__APPLE__) && !defined(G_OS_WIN32)

static void spicy_theme_titlebar_sync(GObject *window, GParamSpec *pspec G_GNUC_UNUSED,
                                      gpointer bar)
{
    gtk_header_bar_set_title(GTK_HEADER_BAR(bar), gtk_window_get_title(GTK_WINDOW(window)));
}

static gboolean spicy_theme_titlebar_state(GtkWidget *window G_GNUC_UNUSED,
                                           GdkEventWindowState *event, gpointer bar)
{
    if (event->changed_mask & GDK_WINDOW_STATE_FULLSCREEN)
        gtk_widget_set_visible(GTK_WIDGET(bar),
                               !(event->new_window_state & GDK_WINDOW_STATE_FULLSCREEN));
    return GDK_EVENT_PROPAGATE;
}

static void spicy_theme_x11_titlebar_realize(GtkWidget *widget, gpointer data G_GNUC_UNUSED)
{
#ifdef GDK_WINDOWING_X11
    GdkWindow *window = gtk_widget_get_window(widget);

    if (window != NULL && GDK_IS_X11_WINDOW(window))
        gdk_x11_window_set_theme_variant(window, (char *)"dark");
#else
    (void)widget;
#endif
}

#endif

#ifdef G_OS_WIN32
typedef HRESULT (WINAPI *SpicyDwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);

static void spicy_theme_win32_titlebar_realize(GtkWidget *widget, gpointer data G_GNUC_UNUSED)
{
    HWND hwnd = (HWND)gdk_win32_window_get_handle(gtk_widget_get_window(widget));
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    SpicyDwmSetWindowAttribute set_attribute;
    BOOL dark = TRUE;
    COLORREF caption = RGB(0x0f, 0x17, 0x2a);
    COLORREF text = RGB(0xf1, 0xf5, 0xf9);
    COLORREF border = RGB(0x33, 0x41, 0x55);

    if (hwnd == NULL || dwm == NULL) {
        if (dwm != NULL)
            FreeLibrary(dwm);
        return;
    }

    set_attribute = (SpicyDwmSetWindowAttribute)(void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (set_attribute != NULL) {
        if (FAILED(set_attribute(hwnd, 20, &dark, sizeof(dark))))
            set_attribute(hwnd, 19, &dark, sizeof(dark));
        set_attribute(hwnd, 34, &border, sizeof(border));
        set_attribute(hwnd, 35, &caption, sizeof(caption));
        set_attribute(hwnd, 36, &text, sizeof(text));
    }
    FreeLibrary(dwm);
}
#endif

void spicy_theme_style_titlebar(GtkWindow *window)
{
#if defined(__APPLE__)
    (void)window;
#elif defined(G_OS_WIN32)
    g_return_if_fail(GTK_IS_WINDOW(window));
    if (gtk_widget_get_realized(GTK_WIDGET(window)))
        spicy_theme_win32_titlebar_realize(GTK_WIDGET(window), NULL);
    g_signal_connect(window, "realize", G_CALLBACK(spicy_theme_win32_titlebar_realize), NULL);
#else
    GtkWidget *bar;
    const gchar *csd = g_getenv("GORIZONT_SPICY_CSD_TITLEBAR");

    g_return_if_fail(GTK_IS_WINDOW(window));
    if (csd == NULL || *csd == '\0' || g_strcmp0(csd, "0") == 0) {
        if (gtk_widget_get_realized(GTK_WIDGET(window)))
            spicy_theme_x11_titlebar_realize(GTK_WIDGET(window), NULL);
        g_signal_connect(window, "realize", G_CALLBACK(spicy_theme_x11_titlebar_realize), NULL);
         return;
    }

    spicy_theme_init();

    bar = gtk_header_bar_new();
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "gvs-titlebar");
    gtk_style_context_add_class(gtk_widget_get_style_context(GTK_WIDGET(window)), "gvs-window");
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(bar), TRUE);
    gtk_header_bar_set_has_subtitle(GTK_HEADER_BAR(bar), FALSE);
    spicy_theme_titlebar_sync(G_OBJECT(window), NULL, bar);
    g_signal_connect_object(window, "notify::title",
                            G_CALLBACK(spicy_theme_titlebar_sync), bar, 0);
    g_signal_connect_object(window, "window-state-event",
                            G_CALLBACK(spicy_theme_titlebar_state), bar, 0);
    gtk_widget_show(bar);
    gtk_window_set_titlebar(window, bar);
#endif
}


#define SPICY_USB_STYLED "spicy-usb-styled"
#define SPICY_USB_DIALOG "spicy-usb-dialog"
#define SPICY_USB_STATUS "spicy-usb-status"
#define SPICY_USB_SPINNER "spicy-usb-spinner"

typedef struct {
    GtkWidget *dialog;
    GtkWidget *list;
    GtkWidget *empty;
    GtkWidget *empty_title;
    GtkWidget *empty_hint;
    SpicyUsbRowStateFunc state_func;
    gpointer state_data;
    guint idle;
    gboolean has_empty;
    gboolean dead;
} SpicyUsbDialog;

static const gchar *const spicy_usb_state_classes[] = {
    [SPICY_USB_ROW_IDLE] = NULL,
    [SPICY_USB_ROW_CONNECTING] = "gvs-state-connecting",
    [SPICY_USB_ROW_CONNECTED] = "gvs-state-connected",
    [SPICY_USB_ROW_ERROR] = "gvs-state-error",
    [SPICY_USB_ROW_UNAVAILABLE] = "gvs-state-unavailable",
};

static gboolean spicy_theme_usb_is_device_row(GtkWidget *child)
{
    return GTK_IS_CHECK_BUTTON(child) &&
           g_object_get_data(G_OBJECT(child), "usb-device") != NULL;
}

static gint spicy_theme_usb_count_devices(GtkWidget *list)
{
    GList *children = gtk_container_get_children(GTK_CONTAINER(list));
    GList *l;
    gint count = 0;

    for (l = children; l != NULL; l = l->next) {
        if (spicy_theme_usb_is_device_row(l->data))
            count++;
    }
    g_list_free(children);
    return count;
}

static void spicy_theme_usb_row_apply(SpicyUsbDialog *d, GtkWidget *row)
{
    GtkStyleContext *style = gtk_widget_get_style_context(row);
    GtkWidget *status = g_object_get_data(G_OBJECT(row), SPICY_USB_STATUS);
    GtkWidget *spinner = g_object_get_data(G_OBJECT(row), SPICY_USB_SPINNER);
    SpicyUsbRowState state = SPICY_USB_ROW_IDLE;
    gchar *text = NULL;
    guint i;

    if (!status || !spinner)
        return;

    if (d->state_func)
        state = d->state_func(row, &text, d->state_data);
    if (state > SPICY_USB_ROW_UNAVAILABLE)
        state = SPICY_USB_ROW_IDLE;

    for (i = 0; i < G_N_ELEMENTS(spicy_usb_state_classes); i++) {
        if (spicy_usb_state_classes[i])
            gtk_style_context_remove_class(style, spicy_usb_state_classes[i]);
    }
    if (spicy_usb_state_classes[state])
        gtk_style_context_add_class(style, spicy_usb_state_classes[state]);

    if (state == SPICY_USB_ROW_CONNECTING) {
        gtk_widget_show(spinner);
        gtk_spinner_start(GTK_SPINNER(spinner));
    } else {
        gtk_spinner_stop(GTK_SPINNER(spinner));
        gtk_widget_hide(spinner);
    }

    if (text && *text) {
        gtk_label_set_text(GTK_LABEL(status), text);
        gtk_widget_set_tooltip_text(status, text);
        gtk_widget_show(gtk_widget_get_parent(status));
    } else {
        gtk_label_set_text(GTK_LABEL(status), "");
        gtk_widget_hide(gtk_widget_get_parent(status));
    }
    g_free(text);
}

static void spicy_theme_usb_infobar_apply(SpicyUsbDialog *d, GtkWidget *infobar, gboolean empty)
{
    if (d->has_empty && empty) {
        gtk_widget_set_no_show_all(infobar, TRUE);
        gtk_widget_hide(infobar);
    }
}

static void spicy_theme_usb_style_child(GtkWidget *child, gpointer data);

static gboolean spicy_theme_usb_refresh_idle(gpointer data)
{
    SpicyUsbDialog *d = data;
    GList *children, *l;
    gboolean empty;

    d->idle = 0;
    if (d->dead)
        return G_SOURCE_REMOVE;

    gtk_container_foreach(GTK_CONTAINER(d->list), spicy_theme_usb_style_child, d);

    empty = spicy_theme_usb_count_devices(d->list) == 0;
    children = gtk_container_get_children(GTK_CONTAINER(d->list));
    for (l = children; l != NULL; l = l->next) {
        if (spicy_theme_usb_is_device_row(l->data))
            spicy_theme_usb_row_apply(d, l->data);
        else if (GTK_IS_INFO_BAR(l->data))
            spicy_theme_usb_infobar_apply(d, l->data, empty);
    }
    g_list_free(children);

    gtk_widget_set_visible(d->empty, d->has_empty && empty);

    return G_SOURCE_REMOVE;
}

static void spicy_theme_usb_schedule(SpicyUsbDialog *d)
{
    if (!d || d->dead || d->idle)
        return;
    d->idle = g_idle_add_full(G_PRIORITY_HIGH_IDLE, spicy_theme_usb_refresh_idle, d, NULL);
}

static void spicy_theme_usb_changed(GtkWidget *widget G_GNUC_UNUSED, gpointer data)
{
    spicy_theme_usb_schedule(data);
}

static void spicy_theme_usb_notify(GObject *object G_GNUC_UNUSED, GParamSpec *pspec G_GNUC_UNUSED,
                                   gpointer data)
{
    spicy_theme_usb_schedule(data);
}

static void spicy_theme_usb_row_toggled(GtkToggleButton *row, gpointer data)
{
    if (gtk_toggle_button_get_active(row))
        g_object_set_data(G_OBJECT(row), SPICY_USB_ROW_ERROR_KEY, NULL);
    spicy_theme_usb_schedule(data);
}

static void spicy_theme_usb_style_row(SpicyUsbDialog *d, GtkWidget *row)
{
    GtkWidget *name, *box, *status_box, *spinner, *status;
    const gchar *text;

    g_object_set_data(G_OBJECT(row), SPICY_USB_STYLED, GINT_TO_POINTER(1));

    gtk_widget_set_direction(row, GTK_TEXT_DIR_RTL);
    gtk_widget_set_margin_start(row, 0);
    gtk_widget_set_hexpand(row, TRUE);

    name = gtk_bin_get_child(GTK_BIN(row));
    if (!name || !GTK_IS_LABEL(name))
        return;

    text = gtk_label_get_text(GTK_LABEL(name));
    gtk_widget_set_tooltip_text(row, text);
    gtk_style_context_add_class(gtk_widget_get_style_context(name), "gvs-row-name");
    gtk_label_set_xalign(GTK_LABEL(name), 0.0);
    gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(name), 36);
    gtk_widget_set_hexpand(name, TRUE);

    if (d == NULL || !spicy_theme_usb_is_device_row(row)) {
        gtk_widget_set_direction(name, GTK_TEXT_DIR_LTR);
        return;
    }

    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_direction(box, GTK_TEXT_DIR_LTR);
    gtk_widget_set_hexpand(box, TRUE);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);

    g_object_ref(name);
    gtk_container_remove(GTK_CONTAINER(row), name);
    gtk_widget_set_direction(name, GTK_TEXT_DIR_LTR);
    gtk_box_pack_start(GTK_BOX(box), name, FALSE, FALSE, 0);
    g_object_unref(name);

    status_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_direction(status_box, GTK_TEXT_DIR_LTR);
    spinner = gtk_spinner_new();
    gtk_widget_set_size_request(spinner, 12, 12);
    gtk_widget_set_no_show_all(spinner, TRUE);
    gtk_box_pack_start(GTK_BOX(status_box), spinner, FALSE, FALSE, 0);
    status = gtk_label_new(NULL);
    gtk_widget_set_direction(status, GTK_TEXT_DIR_LTR);
    gtk_style_context_add_class(gtk_widget_get_style_context(status), "gvs-row-status");
    gtk_label_set_xalign(GTK_LABEL(status), 0.0);
    gtk_label_set_ellipsize(GTK_LABEL(status), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(status), 40);
    gtk_box_pack_start(GTK_BOX(status_box), status, TRUE, TRUE, 0);
    gtk_widget_show_all(status_box);
    gtk_widget_set_no_show_all(status_box, TRUE);
    gtk_widget_hide(status_box);
    gtk_box_pack_start(GTK_BOX(box), status_box, FALSE, FALSE, 0);

    gtk_container_add(GTK_CONTAINER(row), box);
    gtk_widget_show(box);
    gtk_widget_show(name);

    g_object_set_data(G_OBJECT(row), SPICY_USB_STATUS, status);
    g_object_set_data(G_OBJECT(row), SPICY_USB_SPINNER, spinner);

    g_signal_connect(row, "toggled", G_CALLBACK(spicy_theme_usb_row_toggled), d);
    g_signal_connect(row, "notify::sensitive", G_CALLBACK(spicy_theme_usb_notify), d);
}

static void spicy_theme_usb_infobar_icon(GtkWidget *widget, gpointer data G_GNUC_UNUSED)
{
    if (GTK_IS_IMAGE(widget) && gtk_widget_get_parent(widget) &&
        GTK_IS_BOX(gtk_widget_get_parent(widget))) {
        GtkWidget *box = gtk_widget_get_parent(widget);
        const gchar *name = NULL;
        gboolean warning;
        GtkWidget *icon;

        if (gtk_image_get_storage_type(GTK_IMAGE(widget)) == GTK_IMAGE_ICON_NAME)
            gtk_image_get_icon_name(GTK_IMAGE(widget), &name, NULL);
        warning = name && strstr(name, "warning");
        icon = spicy_theme_icon_new(warning ? SPICY_ICON_WARNING : SPICY_ICON_INFO, 18);
        gtk_style_context_add_class(gtk_widget_get_style_context(icon),
                                    warning ? "gvs-icon-warning" : "gvs-icon-info");
        gtk_box_pack_start(GTK_BOX(box), icon, FALSE, FALSE, 0);
        gtk_box_reorder_child(GTK_BOX(box), icon, 0);
        gtk_widget_show(icon);
        gtk_widget_destroy(widget);
        return;
    }
    if (GTK_IS_LABEL(widget)) {
        gtk_label_set_xalign(GTK_LABEL(widget), 0.0);
        gtk_label_set_line_wrap(GTK_LABEL(widget), TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(widget), 48);
        return;
    }
    if (GTK_IS_CONTAINER(widget))
        gtk_container_foreach(GTK_CONTAINER(widget), spicy_theme_usb_infobar_icon, NULL);
}

static void spicy_theme_usb_style_child(GtkWidget *child, gpointer data)
{
    SpicyUsbDialog *d = data;

    if (g_object_get_data(G_OBJECT(child), SPICY_USB_STYLED))
        return;

    if (GTK_IS_CHECK_BUTTON(child)) {
        spicy_theme_usb_style_row(d, child);
    } else if (GTK_IS_INFO_BAR(child)) {
        g_object_set_data(G_OBJECT(child), SPICY_USB_STYLED, GINT_TO_POINTER(1));
        gtk_widget_set_margin_start(child, 0);
        spicy_theme_usb_infobar_icon(gtk_info_bar_get_content_area(GTK_INFO_BAR(child)), NULL);
        if (d)
            spicy_theme_usb_infobar_apply(d, child,
                                          spicy_theme_usb_count_devices(d->list) == 0);
    }
}

void spicy_theme_usb_dialog_update(GtkWidget *usb_widget)
{
    SpicyUsbDialog *d;

    g_return_if_fail(GTK_IS_CONTAINER(usb_widget));
    d = g_object_get_data(G_OBJECT(usb_widget), SPICY_USB_DIALOG);
    gtk_container_foreach(GTK_CONTAINER(usb_widget), spicy_theme_usb_style_child, d);
    spicy_theme_usb_schedule(d);
}

static void spicy_theme_usb_added(GtkContainer *list, GtkWidget *child, gpointer data)
{
    spicy_theme_usb_style_child(child, data);
    spicy_theme_usb_schedule(data);
    (void)list;
}

static void spicy_theme_usb_removed(GtkContainer *list G_GNUC_UNUSED,
                                    GtkWidget *child G_GNUC_UNUSED, gpointer data)
{
    spicy_theme_usb_schedule(data);
}

static void spicy_theme_usb_subtitle_sync(GObject *source, GParamSpec *pspec G_GNUC_UNUSED,
                                          gpointer subtitle)
{
    gtk_label_set_text(GTK_LABEL(subtitle), gtk_label_get_text(GTK_LABEL(source)));
}

static GtkWidget *spicy_theme_usb_find_label(GtkWidget *usb_widget)
{
    GList *children = gtk_container_get_children(GTK_CONTAINER(usb_widget));
    GtkWidget *label = NULL;
    GList *l;

    for (l = children; l != NULL; l = l->next) {
        if (GTK_IS_LABEL(l->data)) {
            label = l->data;
            break;
        }
    }
    g_list_free(children);
    return label;
}

static void spicy_theme_usb_dialog_destroyed(GtkWidget *dialog G_GNUC_UNUSED, gpointer data)
{
    SpicyUsbDialog *d = data;

    d->dead = TRUE;
    if (d->idle) {
        g_source_remove(d->idle);
        d->idle = 0;
    }
}

static void spicy_theme_usb_dialog_free(gpointer data)
{
    SpicyUsbDialog *d = data;

    if (d->idle)
        g_source_remove(d->idle);
    g_free(d);
}

GtkWidget *spicy_theme_usb_dialog_new(GtkWindow *parent, GtkWidget *usb_widget,
                                      const gchar *title, const gchar *close_label)
{
    GtkWidget *dialog, *card, *subtitle, *source, *empty, *tile, *icon, *label;
    SpicyUsbDialog *d;

    dialog = spicy_theme_card_dialog_new(parent, title, SPICY_ICON_USB, NULL, 440,
                                         &card, &subtitle);

    d = g_new0(SpicyUsbDialog, 1);
    d->dialog = dialog;
    d->list = usb_widget;
    g_object_set_data_full(G_OBJECT(dialog), SPICY_USB_DIALOG, d, spicy_theme_usb_dialog_free);
    g_object_set_data(G_OBJECT(usb_widget), SPICY_USB_DIALOG, d);
    g_signal_connect(dialog, "destroy", G_CALLBACK(spicy_theme_usb_dialog_destroyed), d);

    source = spicy_theme_usb_find_label(usb_widget);
    if (source) {
        gtk_label_set_text(GTK_LABEL(subtitle), gtk_label_get_text(GTK_LABEL(source)));
        g_signal_connect_object(source, "notify::label",
                                G_CALLBACK(spicy_theme_usb_subtitle_sync), subtitle, 0);
        g_signal_connect(source, "notify::label", G_CALLBACK(spicy_theme_usb_notify), d);
        gtk_widget_set_no_show_all(source, TRUE);
        gtk_widget_hide(source);
    } else {
        gtk_widget_hide(subtitle);
        gtk_widget_set_no_show_all(subtitle, TRUE);
    }

    empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(empty), "gvs-empty");
    gtk_widget_set_margin_top(empty, 18);
    gtk_widget_set_margin_bottom(empty, 6);
    gtk_widget_set_margin_start(empty, 24);
    gtk_widget_set_margin_end(empty, 24);
    d->empty = empty;
    tile = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(tile), "gvs-tile");
    gtk_style_context_add_class(gtk_widget_get_style_context(tile), "gvs-tile-muted");
    gtk_widget_set_halign(tile, GTK_ALIGN_CENTER);
    icon = spicy_theme_icon_new(SPICY_ICON_USB, 22);
    gtk_widget_set_halign(icon, GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(tile), icon, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(empty), tile, FALSE, FALSE, 4);
    label = gtk_label_new(NULL);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "gvs-empty-title");
    gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_CENTER);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_box_pack_start(GTK_BOX(empty), label, FALSE, FALSE, 0);
    d->empty_title = label;
    label = gtk_label_new(NULL);
    gtk_style_context_add_class(gtk_widget_get_style_context(label), "gvs-card-subtitle");
    gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_CENTER);
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 44);
    gtk_box_pack_start(GTK_BOX(empty), label, FALSE, FALSE, 0);
    d->empty_hint = label;
    gtk_widget_show_all(empty);
    gtk_widget_set_no_show_all(empty, TRUE);
    gtk_widget_hide(empty);
    gtk_box_pack_start(GTK_BOX(card), empty, FALSE, FALSE, 0);

    gtk_style_context_add_class(gtk_widget_get_style_context(usb_widget), "gvs-usb-list");
    gtk_box_set_spacing(GTK_BOX(usb_widget), 2);
    g_signal_connect(usb_widget, "add", G_CALLBACK(spicy_theme_usb_added), d);
    g_signal_connect(usb_widget, "remove", G_CALLBACK(spicy_theme_usb_removed), d);
    gtk_box_pack_start(GTK_BOX(card), usb_widget, TRUE, TRUE, 0);

    spicy_theme_card_add_footer(dialog, card, close_label);

    spicy_theme_usb_dialog_update(usb_widget);
    return dialog;
}

void spicy_theme_usb_dialog_set_state_func(GtkWidget *dialog, SpicyUsbRowStateFunc func,
                                           gpointer user_data)
{
    SpicyUsbDialog *d = g_object_get_data(G_OBJECT(dialog), SPICY_USB_DIALOG);

    g_return_if_fail(d != NULL);
    d->state_func = func;
    d->state_data = user_data;
    spicy_theme_usb_schedule(d);
}

void spicy_theme_usb_dialog_set_empty_text(GtkWidget *dialog, const gchar *title,
                                           const gchar *hint)
{
    SpicyUsbDialog *d = g_object_get_data(G_OBJECT(dialog), SPICY_USB_DIALOG);

    g_return_if_fail(d != NULL);
    gtk_label_set_text(GTK_LABEL(d->empty_title), title ? title : "");
    gtk_label_set_text(GTK_LABEL(d->empty_hint), hint ? hint : "");
    gtk_widget_set_visible(d->empty_hint, hint && *hint);
    d->has_empty = title && *title;
    spicy_theme_usb_schedule(d);
}