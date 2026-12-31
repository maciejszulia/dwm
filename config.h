/* See LICENSE file for copyright and license details. */

/* appearance */
static const unsigned int borderpx  = 1;        /* border pixel of windows */
static const unsigned int snap      = 12;       /* snap pixel */
static const int showbar            = 1;        /* 0 means no bar */
static const int topbar             = 1;        /* 0 means bottom bar */
static const int barheightpx        = 5;        /* pixels added above+below bar text */
static const char *fonts[]          = { "JetBrainsMono Nerd Font:size=11" };
static const int framepx            = 5;        /* bevelled edge around a window */
static const int taskw              = 220;      /* widest taskbar button */
static const char *titlefonts[]     = { "DejaVu Sans Condensed:bold:size=10" };
static const char *taskfonts[]      = { "DejaVu Sans Condensed:size=10" };
static const char dmenufont[]       = "JetBrainsMono Nerd Font:size=11";
static const char col_gray1[]       = "#222222";
static const char col_gray2[]       = "#444444";
static const char col_gray3[]       = "#bbbbbb";
static const char col_gray4[]       = "#eeeeee";
static const char col_cyan[]        = "#005577";
static const char col_dim[]         = "#6f6f6f";  /* labels, behind their values */
static const char col_caut[]        = "#e5c07b";  /* limit running low */
/* weather forecast on the bar; bytes 6-8 in the status. dwmblocks click signals start at 9 */
static const char col_snow[]        = "#a8d8ff";
static const char col_rain[]        = "#5c9dff";
static const char col_sun[]         = "#ffd75f";
static const char *colors[][3]      = {
	/*               fg         bg         border   */
	[SchemeNorm] = { col_gray4, col_gray1, col_gray2 },
	[SchemeSel]  = { col_gray4, col_cyan,  col_cyan  },
	[SchemeWarn] = { "#ff4444", col_gray1, col_gray2 },
	[SchemeDim]  = { col_dim,   col_gray1, col_gray2 },
	[SchemeCaut] = { col_caut,  col_gray1, col_gray2 },
	[SchemeSnow] = { col_snow,  col_gray1, col_gray2 },
	[SchemeRain] = { col_rain,  col_gray1, col_gray2 },
	[SchemeSun]  = { col_sun,   col_gray1, col_gray2 },
};

/* Windows 98 shapes in the colors of the bar */
static const char *w98colors[WLast] = {
	[WFace]   = "#363636", [WLight] = "#4a4a4a", [WHilite] = "#848484",
	[WShadow] = "#212121", [WDark]  = "#050505",
	[WText]   = "#eeeeee", [WDim]   = "#a0a0a0", [WUrg]    = "#ffd75f",
	[WActA]   = "#005577", [WActB]  = "#1f86ac", /* title of the active window, left to right */
	[WInA]    = "#3c3c3c", [WInB]   = "#585858",
	[WFlag1]  = "#d9593d", [WFlag2] = "#6fae3f", [WFlag3]  = "#3f87c9", [WFlag4] = "#e5c07b",
};

/* tagging */
static const char *tags[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9",
                              "1.1", "2.1", "3.1", "4.1", "5.1", "6.1", "7.1", "8.1", "9.1" };

static const Rule rules[] = {
	/* xprop(1):
	 *	WM_CLASS(STRING) = instance, class
	 *	WM_NAME(STRING) = title
	 */
	/* class      instance    title       tags mask     isfloating   monitor */
	{ "Gimp",     NULL,       NULL,       0,            1,           -1 },
	{ "Firefox",  NULL,       NULL,       1 << 8,       0,           -1 },
	/* st -c <class> ustawia WM_CLASS, wiec terminale agro trafiaja na stale tagi */
	{ "agro-watch", NULL,     NULL,       1 << 0,       0,           -1 },
	{ "agro-omx",   NULL,     NULL,       1 << 8,       0,           -1 },
};

/* layout(s) */
static const float mfact     = 0.50; /* factor of master area size [0.05..0.95] */
static const int nmaster     = 1;    /* number of clients in master area */
static const int resizehints = 0;    /* 0 keeps tiled splits exact */
static const int lockfullscreen = 1; /* 1 will force focus on the fullscreen window */
static const int refreshrate = 120;  /* refresh rate (per second) for client move/resize */

static const Layout layouts[] = {
	/* symbol     arrange function */
	{ "[]=",      tile },    /* first entry is default */
	{ "><>",      NULL },    /* no layout function means floating behavior */
	{ "[M]",      monocle },
};

/* key definitions */
#define MODKEY Mod4Mask
#define TAGKEYS(MOD,KEY,TAG) \
	{ MOD,                          KEY,      cycleview,      {.ui = 1 << TAG} }, \
	{ MOD|ControlMask,              KEY,      toggleview,     {.ui = 1 << TAG} }, \
	{ MOD|ShiftMask,                KEY,      tag,            {.ui = 1 << TAG} }, \
	{ MOD|ControlMask|ShiftMask,    KEY,      toggletag,      {.ui = 1 << TAG} },

/* helper for spawning shell commands in the pre dwm-5.0 fashion */
#define SHCMD(cmd) { .v = (const char*[]){ "/bin/sh", "-c", cmd, NULL } }
#define STATUSBAR "dwmblocks"

/* commands */
static char dmenumon[2] = "0"; /* component of dmenucmd, manipulated in spawn() */
static const char *dmenucmd[] = { "dmenu_run", "-m", dmenumon, "-fn", dmenufont, "-nb", col_gray1, "-nf", col_gray3, "-sb", col_cyan, "-sf", col_gray4, NULL };
static const char *clipcmd[] = { "clipmenu", NULL };
static const char *volu[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "+5%", NULL };
static const char *vold[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "-5%", NULL };
static const char *volt[] = { "pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL };
static const char *briu[] = { "/home/ms/.local/bin/brightness-up", NULL };
static const char *brid[] = { "/home/ms/.local/bin/brightness-down", NULL };
static const char *xfvolu[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "+5%", NULL };
static const char *xfvold[] = { "pactl", "set-sink-volume", "@DEFAULT_SINK@", "-5%", NULL };
static const char *xfvolm[] = { "pactl", "set-sink-mute", "@DEFAULT_SINK@", "toggle", NULL };
static const char *xfmicm[] = { "pactl", "set-source-mute", "@DEFAULT_SOURCE@", "toggle", NULL };
static const char *xfbriu[] = { "/home/ms/.local/bin/brightness-up", NULL };
static const char *xfbrid[] = { "/home/ms/.local/bin/brightness-down", NULL };
static const char *scrfull[] = { "/home/ms/.local/bin/screenshot-full", NULL };
static const char *scrarea[] = { "/home/ms/.local/bin/screenshot-area", NULL };
static const char *scrwin[]  = { "/home/ms/.local/bin/screenshot-window", NULL };
static const char *cheatcmd[] = { "st", "-e", "/home/ms/.local/bin/sciaga", NULL };
static const char *omxviewcmd[] = { "st", "-e", "/home/ms/.local/bin/omx-podglad", NULL };
static const char *speechcmd[] = { "/home/ms/bin/speech-to-codex-record", "toggle", NULL };
static const char *termcmd[]  = { "st", "-g", "120x36", NULL };
static const char *startcmd[] = { "jgmenu_run", NULL };
static const char *lockcmd[]  = { "slock", NULL };
static const char *filescmd[] = { "pcmanfm", NULL };
static const char *topcmd[]   = { "st", "-g", "140x44", "-e", "btop", NULL };

static const Key keys[] = {
	/* modifier                     key        function        argument */
	{ MODKEY,                       XK_p,      spawn,          {.v = dmenucmd } },
	{ MODKEY,                       XK_v,      spawn,          {.v = clipcmd } },
	{ Mod3Mask,                      XK_slash,  spawn,          {.v = speechcmd } },
	{ MODKEY,                       XK_equal,  spawn,          {.v = volu } },
	{ MODKEY,                       XK_minus,  spawn,          {.v = vold } },
	{ MODKEY,                       XK_F1,     spawn,          {.v = volt } },
	{ MODKEY|ShiftMask,             XK_equal,  spawn,          {.v = briu } },
	{ MODKEY|ShiftMask,             XK_minus,  spawn,          {.v = brid } },
	{ 0,                            XF86XK_AudioRaiseVolume,  spawn, {.v = xfvolu } },
	{ 0,                            XF86XK_AudioLowerVolume,  spawn, {.v = xfvold } },
	{ 0,                            XF86XK_AudioMute,         spawn, {.v = xfvolm } },
	{ 0,                            XF86XK_AudioMicMute,      spawn, {.v = xfmicm } },
	{ 0,                            XF86XK_MonBrightnessUp,   spawn, {.v = xfbriu } },
	{ 0,                            XF86XK_MonBrightnessDown, spawn, {.v = xfbrid } },
	{ 0,                            XK_Print,  spawn,          {.v = scrfull } },
	{ ShiftMask,                    XK_Print,  spawn,          {.v = scrarea } },
	{ Mod1Mask,                     XK_Print,  spawn,          {.v = scrwin } },
	{ MODKEY,                       XK_F12,    spawn,          {.v = cheatcmd } },
	{ MODKEY,                       XK_F9,     spawn,          {.v = omxviewcmd } },
	{ MODKEY,                       XK_F11,    settile50,      {0} },
	{ MODKEY|ShiftMask,             XK_Return, spawn,          {.v = termcmd } },
	{ MODKEY,                       XK_b,      togglebar,      {0} },
	{ MODKEY,                       XK_j,      focusstack,     {.i = +1 } },
	{ MODKEY,                       XK_k,      focusstack,     {.i = -1 } },
	{ MODKEY,                       XK_i,      incnmaster,     {.i = +1 } },
	{ MODKEY,                       XK_d,      showdesktop,    {.i = -1 } },
	{ MODKEY,                       XK_h,      setmfact,       {.f = -0.05} },
	{ MODKEY,                       XK_l,      lockscreen,     {.f = +0.05} },
	{ MODKEY,                       XK_Return, zoom,           {0} },
	{ MODKEY,                       XK_Tab,    view,           {0} },
	{ MODKEY|ShiftMask,             XK_c,      killclient,     {0} },
	{ MODKEY,                       XK_t,      setlayout,      {.v = &layouts[0]} },
	{ MODKEY,                       XK_f,      setlayout,      {.v = &layouts[1]} },
	{ MODKEY,                       XK_m,      setlayout,      {.v = &layouts[2]} },
	{ MODKEY,                       XK_space,  setlayout,      {0} },
	{ MODKEY|ShiftMask,             XK_space,  togglefloating, {0} },
	{ MODKEY,                       XK_0,      view,           {.ui = ~0 } },
	{ MODKEY|ShiftMask,             XK_0,      tag,            {.ui = ~0 } },
	{ MODKEY,                       XK_comma,  focusmon,       {.i = -1 } },
	{ MODKEY,                       XK_period, focusmon,       {.i = +1 } },
	{ MODKEY|ShiftMask,             XK_comma,  tagmon,         {.i = -1 } },
	{ MODKEY|ShiftMask,             XK_period, tagmon,         {.i = +1 } },
	/* Windows 10. Mod alone opens the start menu, see keyrelease(). Mod+d, Mod+l and
	 * Mod+arrows keep their dwm meaning while the windows are tiled */
	{ Mod1Mask,                     XK_Tab,    alttab,         {.i = +1 } },
	{ Mod1Mask|ShiftMask,           XK_Tab,    alttab,         {.i = -1 } },
	{ Mod1Mask,                     XK_F4,     killclient,     {0} },
	{ MODKEY,                       XK_Left,   snapkey,        {.i = 0 } },
	{ MODKEY,                       XK_Right,  snapkey,        {.i = 1 } },
	{ MODKEY,                       XK_Up,     snapkey,        {.i = 2 } },
	{ MODKEY,                       XK_Down,   snapkey,        {.i = 3 } },
	{ MODKEY|ShiftMask,             XK_Left,   movemon,        {.i = -1 } },
	{ MODKEY|ShiftMask,             XK_Right,  movemon,        {.i = +1 } },
	{ MODKEY|ControlMask,           XK_Left,   shiftdesk,      {.i = -1 } },
	{ MODKEY|ControlMask,           XK_Right,  shiftdesk,      {.i = +1 } },
	{ MODKEY|ControlMask,           XK_d,      newdesk,        {0} },
	{ MODKEY,                       XK_e,      spawn,          {.v = filescmd } },
	{ MODKEY,                       XK_r,      spawn,          {.v = dmenucmd } },
	{ MODKEY|ShiftMask,             XK_s,      spawn,          {.v = scrarea } },
	{ ControlMask|ShiftMask,        XK_Escape, spawn,          {.v = topcmd } },
	{ MODKEY,                       XK_Prior,  shiftview,      {.i = -1 } },
	{ MODKEY,                       XK_Next,   shiftview,      {.i = +1 } },
	TAGKEYS(MODKEY,                 XK_1,                      0)
	TAGKEYS(MODKEY,                 XK_2,                      1)
	TAGKEYS(MODKEY,                 XK_3,                      2)
	TAGKEYS(MODKEY,                 XK_4,                      3)
	TAGKEYS(MODKEY,                 XK_5,                      4)
	TAGKEYS(MODKEY,                 XK_6,                      5)
	TAGKEYS(MODKEY,                 XK_7,                      6)
	TAGKEYS(MODKEY,                 XK_8,                      7)
	TAGKEYS(MODKEY,                 XK_9,                      8)
	TAGKEYS(MODKEY|Mod1Mask,        XK_1,                      9)
	TAGKEYS(MODKEY|Mod1Mask,        XK_2,                      10)
	TAGKEYS(MODKEY|Mod1Mask,        XK_3,                      11)
	TAGKEYS(MODKEY|Mod1Mask,        XK_4,                      12)
	TAGKEYS(MODKEY|Mod1Mask,        XK_5,                      13)
	TAGKEYS(MODKEY|Mod1Mask,        XK_6,                      14)
	TAGKEYS(MODKEY|Mod1Mask,        XK_7,                      15)
	TAGKEYS(MODKEY|Mod1Mask,        XK_8,                      16)
	TAGKEYS(MODKEY|Mod1Mask,        XK_9,                      17)
	{ MODKEY|ControlMask|ShiftMask, XK_q,      quit,           {1} },
};

/* button definitions */
/* click can be ClkTagBar, ClkLtSymbol, ClkStatusText, ClkWinTitle, ClkClientWin, or ClkRootWin */
static const Button buttons[] = {
	/* click                event mask      button          function        argument */
	{ ClkLtSymbol,          0,              Button1,        setlayout,      {0} },
	{ ClkLtSymbol,          0,              Button3,        setlayout,      {.v = &layouts[2]} },
	{ ClkWinTitle,          0,              Button2,        zoom,           {0} },
	{ ClkStatusText,        0,              Button1,        sigstatusbar,   {.i = 1} },
	{ ClkStatusText,        0,              Button2,        sigstatusbar,   {.i = 2} },
	{ ClkStatusText,        0,              Button3,        sigstatusbar,   {.i = 3} },
	{ ClkStatusText,        0,              Button4,        sigstatusbar,   {.i = 4} },
	{ ClkStatusText,        0,              Button5,        sigstatusbar,   {.i = 5} },
	{ ClkStatusText,        0,              6,              sigstatusbar,   {.i = 6} },
	{ ClkStatusText,        0,              7,              sigstatusbar,   {.i = 7} },
	{ ClkStatusText,        0,              8,              sigstatusbar,   {.i = 8} },
	{ ClkStatusText,        0,              9,              sigstatusbar,   {.i = 9} },
	{ ClkClientWin,         MODKEY,         Button1,        movemouse,      {0} },
	{ ClkClientWin,         MODKEY,         Button2,        togglefloating, {0} },
	{ ClkClientWin,         MODKEY,         Button3,        resizemouse,    {0} },
	{ ClkTagBar,            0,              Button1,        view,           {0} },
	{ ClkTagBar,            0,              Button4,        shiftview,      {.i = -1} },
	{ ClkTagBar,            0,              Button5,        shiftview,      {.i = +1} },
	{ ClkTagBar,            0,              Button3,        toggleview,     {0} },
	{ ClkTagBar,            MODKEY,         Button1,        tag,            {0} },
	{ ClkTagBar,            MODKEY,         Button3,        toggletag,      {0} },
};
