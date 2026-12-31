/* dwm98: Windows style frames, taskbar, snapping and window switching. Included by dwm.c.
 *
 * A frame is a separate window stacked right below its client, never its parent, so xdotool
 * and the okna-* scripts keep seeing plain top-level clients. c->x and c->y are the outer
 * corner of the frame, c->w and c->h the size of the client itself.
 *
 * Drawing is deferred: handlers set c->dirty, bardirty or taskdirty, w98flush() draws once the event
 * queue is empty. A burst of title changes costs one redraw. */

#define GRADSTEPS 32
#define MAXTASKS  64

typedef struct { int start, x0, w, pager, cell, n; Client *c[MAXTASKS]; } Tasks;

static Clr w98[WLast];
static Clr textscm[3], dimscm[3], urgscm[3];
static Fnt *barfont, *titlefont, *taskfont;
static int startw, cellw; /* start button, desktop number */
static unsigned long grad[2][GRADSTEPS];
static Window tabwin, preview;
static Atom dwmwin98;

/* primitives; everything but the plain frame edges goes through the drw pixmap */

static void
fill(Drawable d, int x, int y, int w, int h, unsigned long px)
{
	if (w <= 0 || h <= 0)
		return;
	XSetForeground(dpy, drw->gc, px);
	XFillRectangle(dpy, d, drw->gc, x, y, w, h);
}

static void
bevel(Drawable d, int x, int y, int w, int h, int down)
{
	unsigned long tl = w98[down ? WDark : WHilite].pixel, br = w98[down ? WHilite : WDark].pixel;
	unsigned long tl2 = w98[down ? WShadow : WLight].pixel, br2 = w98[down ? WLight : WShadow].pixel;

	fill(d, x, y, w - 1, 1, tl);
	fill(d, x, y, 1, h - 1, tl);
	fill(d, x, y + h - 1, w, 1, br);
	fill(d, x + w - 1, y, 1, h, br);
	fill(d, x + 1, y + 1, w - 3, 1, tl2);
	fill(d, x + 1, y + 1, 1, h - 3, tl2);
	fill(d, x + 1, y + h - 2, w - 2, 1, br2);
	fill(d, x + w - 2, y + 1, 1, h - 2, br2);
}

static void
gradient(int x, int y, int w, int h, int active)
{
	int i;

	for (i = 0; i < GRADSTEPS; i++)
		fill(drw->drawable, x + w * i / GRADSTEPS, y,
			w * (i + 1) / GRADSTEPS - w * i / GRADSTEPS, h, grad[active][i]);
}

/* text over whatever is already in the pixmap */
static void
label(Fnt *font, Clr *scm, int x, int y, int w, int h, int pad, const char *text)
{
	if (w <= pad)
		return;
	drw_setfontset(drw, font);
	drw_setscheme(drw, scm);
	drw->nobg = 1;
	drw_text(drw, x, y, w, h, pad, text, 0);
	drw->nobg = 0;
	drw_setfontset(drw, barfont);
}

static int
labelw(Fnt *font, const char *text)
{
	int w;

	drw_setfontset(drw, font);
	w = drw_fontset_getwidth(drw, text);
	drw_setfontset(drw, barfont);
	return w;
}

static void
setupw98(void)
{
	static const unsigned int shape[16] = {
		[EdgeL] = XC_left_side, [EdgeR] = XC_right_side,
		[EdgeT] = XC_top_side, [EdgeB] = XC_bottom_side,
		[EdgeT|EdgeL] = XC_top_left_corner, [EdgeT|EdgeR] = XC_top_right_corner,
		[EdgeB|EdgeL] = XC_bottom_left_corner, [EdgeB|EdgeR] = XC_bottom_right_corner,
	};
	XColor col;
	Clr *a, *b;
	int i, j;

	barfont = drw->fonts;
	if (!(titlefont = drw_fontset_create(drw, titlefonts, LENGTH(titlefonts)))
	|| !(taskfont = drw_fontset_create(drw, taskfonts, LENGTH(taskfonts))))
		die("no fonts could be loaded.");
	drw_setfontset(drw, barfont);
	for (i = 0; i < WLast; i++)
		drw_clr_create(drw, &w98[i], w98colors[i]);
	textscm[ColFg] = w98[WText];
	dimscm[ColFg] = w98[WDim];
	urgscm[ColFg] = w98[WUrg];
	textscm[ColBg] = dimscm[ColBg] = urgscm[ColBg] = w98[WFace];
	for (j = 0; j < 2; j++)
		for (i = 0; i < GRADSTEPS; i++) {
			a = &w98[j ? WActA : WInA];
			b = &w98[j ? WActB : WInB];
#define MIX(F) ((a->color.F * (GRADSTEPS - 1 - i) + b->color.F * i) / (GRADSTEPS - 1))
			col.red = MIX(red);
			col.green = MIX(green);
			col.blue = MIX(blue);
#undef MIX
			col.flags = DoRed|DoGreen|DoBlue;
			grad[j][i] = XAllocColor(dpy, DefaultColormap(dpy, screen), &col)
				? col.pixel : a->pixel;
		}
	for (i = 1; i < 16; i++)
		if (shape[i])
			edgecur[i] = XCreateFontCursor(dpy, shape[i]);
	titleh = titlefont->h + 5;
	tbh = taskfont->h + 12;
	startw = labelw(titlefont, "Start") + tbh + 6;
	cellw = labelw(titlefont, "9") + 14;
	motifhints = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
	dwmwin98 = XInternAtom(dpy, "_DWM_WIN98", False);
}

/* frames */

static Client *
frametoclient(Window w)
{
	Client *c;
	Monitor *m;

	if (w == root || w == None)
		return NULL;
	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			if (c->frame == w)
				return c;
	return NULL;
}

/* a client that draws its own title bar says so in the Motif hints */
static int
wantsdecor(Client *c)
{
	unsigned long n, extra;
	unsigned char *p = NULL;
	Atom real, type = getatomprop(c, netatom[NetWMWindowType]);
	int format, want = 1;

	if (type != None && (type == netatom[NetWMWindowTypeSplash]
	|| type == netatom[NetWMWindowTypeDock] || type == netatom[NetWMWindowTypeNotification]))
		return 0;
	if (XGetWindowProperty(dpy, c->win, motifhints, 0L, 5L, False, motifhints,
			&real, &format, &n, &extra, &p) == Success && p) {
		if (n >= 3 && format == 32 && (((long *)p)[0] & 2) && ((long *)p)[2] == 0)
			want = 0;
		XFree(p);
	}
	return want;
}

static void
setdecor(Client *c, int on)
{
	XSetWindowAttributes wa = {
		.override_redirect = True,
		.background_pixel = w98[WFace].pixel,
		.bit_gravity = NorthWestGravity,
		.event_mask = BUTTONMASK|ExposureMask|PointerMotionMask|EnterWindowMask
	};
	long ext[4];

	c->fb = on ? framepx : 0;
	c->th = on ? titleh : 0;
	c->bw = on || c->isfullscreen ? 0 : borderpx;
	if (on && !c->frame)
		c->frame = XCreateWindow(dpy, root, -2 * WIDTH(c), 0, WIDTH(c), HEIGHT(c), 0,
			DefaultDepth(dpy, screen), CopyFromParent, DefaultVisual(dpy, screen),
			CWOverrideRedirect|CWBackPixel|CWBitGravity|CWEventMask, &wa);
	if (c->frame) {
		if (on)
			XMapWindow(dpy, c->frame);
		else
			XUnmapWindow(dpy, c->frame);
	}
	ext[0] = ext[1] = ext[3] = c->fb;
	ext[2] = c->fb + c->th;
	XChangeProperty(dpy, c->win, netatom[NetFrameExtents], XA_CARDINAL, 32,
		PropModeReplace, (unsigned char *)ext, 4);
	c->dirty = 1;
}

/* title bar button i (0 minimize, 1 maximize, 2 close), in frame coordinates */
static void
btnrect(Client *c, int i, int *x, int *y, int *w, int *h)
{
	*h = c->th - 5;
	*w = *h + 3;
	*y = c->fb + 2;
	*x = WIDTH(c) - c->fb - 2 - *w * (3 - i) - (i < 2 ? 2 : 0);
}

static int
framehit(Client *c, int x, int y)
{
	int i, bx, by, bw, bh_, w = WIDTH(c), h = HEIGHT(c), grip = c->fb + c->th, edge = 0;

	for (i = 0; i < 3; i++) {
		btnrect(c, i, &bx, &by, &bw, &bh_);
		if (x >= bx && x < bx + bw && y >= by && y < by + bh_)
			return HitMin + i;
	}
	if (x < c->fb || y < c->fb || x >= w - c->fb || y >= h - c->fb) {
		/* a corner reaches further than the edge is thick */
		edge |= x < grip ? EdgeL : x >= w - grip ? EdgeR : 0;
		edge |= y < grip ? EdgeT : y >= h - grip ? EdgeB : 0;
		return edge;
	}
	return HitTitle;
}

static void
drawbtn(Client *c, int i)
{
	Drawable d = drw->drawable;
	unsigned long fg = w98[WText].pixel;
	int x, y, w, h, s, k, down = c->down == HitMin + i;

	btnrect(c, i, &x, &y, &w, &h);
	fill(d, x, y, w, h, w98[WFace].pixel);
	bevel(d, x, y, w, h, down);
	s = h - 7; /* glyph size */
	x += (w - s) / 2 + down;
	y += (h - s) / 2 + down;
	if (i == 0) {
		fill(d, x, y + s - 2, s - 2, 2, fg);
	} else if (i == 1 && c->snap == SnapAll) {
		fill(d, x + 2, y, s - 2, 2, fg);
		fill(d, x + s - 1, y, 1, s - 3, fg);
		fill(d, x, y + 3, s - 2, 2, fg);
		fill(d, x, y + 3, 1, s - 3, fg);
		fill(d, x + s - 3, y + 3, 1, s - 3, fg);
		fill(d, x, y + s - 1, s - 2, 1, fg);
	} else if (i == 1) {
		fill(d, x, y, s, 2, fg);
		fill(d, x, y, 1, s, fg);
		fill(d, x + s - 1, y, 1, s, fg);
		fill(d, x, y + s - 1, s, 1, fg);
	} else
		for (k = 0; k < s; k++) {
			fill(d, x + k, y + k, 2, 1, fg);
			fill(d, x + s - 1 - k, y + k, 2, 1, fg);
		}
}

static void
drawframe(Client *c)
{
	int w = WIDTH(c), h = HEIGHT(c), top = c->fb + c->th, bx, by, bw, bh_, i;
	int active = c == selmon->sel;
	unsigned long face = w98[WFace].pixel;

	/* the title bar is kept: a desktop switch exposes every frame and changes two */
	if (c->dirty != 2 || c->capw != w) {
		if (c->capw != w) {
			if (c->cap)
				XFreePixmap(dpy, c->cap);
			c->cap = XCreatePixmap(dpy, root, c->capw = w, top, DefaultDepth(dpy, screen));
		}
		fill(drw->drawable, 0, 0, w, top, face);
		bevel(drw->drawable, 0, 0, w, h, 0); /* clipped to the pixmap: only its top is copied */
		gradient(c->fb, c->fb, w - 2 * c->fb, c->th - 1, active);
		btnrect(c, 0, &bx, &by, &bw, &bh_);
		label(titlefont, active ? textscm : dimscm, c->fb, c->fb, bx - c->fb - 4, c->th - 1, 5, c->name);
		for (i = 0; i < 3; i++)
			drawbtn(c, i);
		XCopyArea(dpy, drw->drawable, c->cap, drw->gc, 0, 0, w, top, 0, 0);
	}
	c->dirty = 0;
	XCopyArea(dpy, c->cap, c->frame, drw->gc, 0, 0, w, top, 0, 0);
	fill(c->frame, 2, top, c->fb - 2, h - top - 2, face);
	fill(c->frame, w - c->fb, top, c->fb - 2, h - top - 2, face);
	fill(c->frame, 2, h - c->fb, w - 4, c->fb - 2, face);
	bevel(c->frame, 0, 0, w, h, 0);
}

/* taskbar */

static void
tasklayout(Monitor *m, Tasks *t)
{
	Client *c;
	int i, n = 0;

	for (c = m->clients; c && n < MAXTASKS; c = c->next)
		if (c->tags & m->tagset[m->seltags])
			t->c[n++] = c;
	for (i = 0; i < n / 2; i++) { /* dwm lists the newest first, a taskbar last */
		c = t->c[i];
		t->c[i] = t->c[n - 1 - i];
		t->c[n - 1 - i] = c;
	}
	t->n = n;
	t->start = startw;
	t->x0 = t->start + 10;
	t->cell = cellw;
	t->pager = m->ww - t->cell * SUBTAG - 4;
	t->w = n ? MIN(taskw, (t->pager - 8 - t->x0) / n) : 0;
}

static void
drawtask(Monitor *m)
{
	Drawable d = drw->drawable;
	Tasks t;
	Client *c;
	unsigned int occ = 0, urg = 0, shown = m->tagset[m->seltags];
	int i, x, s = tbh / 4 - 1, y = (tbh - 2 * s) / 2, down, h = tbh - 5;

	tasklayout(m, &t);
	fill(d, 0, 0, m->ww, tbh, w98[WFace].pixel);
	fill(d, 0, 0, m->ww, 1, w98[WHilite].pixel);
	bevel(d, 3, 3, t.start - 3, h, 0);
	for (i = 0; i < 4; i++)
		fill(d, 11 + i % 2 * (s + 1), y + i / 2 * (s + 1), s, s, w98[WFlag1 + i].pixel);
	label(titlefont, textscm, 11 + 2 * s, 3, t.start - 14 - 2 * s, h, 8, "Start");
	for (i = 0, x = t.x0; i < t.n; i++, x += t.w) {
		c = t.c[i];
		down = c == m->sel;
		bevel(d, x, 3, t.w - 3, h, down);
		if (down)
			fill(d, x + 2, 5, t.w - 7, h - 4, w98[WShadow].pixel);
		label(down ? titlefont : taskfont, c->isurgent ? urgscm : c->ismin ? dimscm : textscm,
			x, 3 + down, t.w - 8, h, 8, c->name);
	}
	for (c = m->clients; c; c = c->next) {
		occ |= c->tags;
		if (c->isurgent)
			urg |= c->tags;
	}
	for (i = 0, x = t.pager; i < SUBTAG; i++, x += t.cell) {
		down = (shown | shown >> SUBTAG) >> i & 1;
		bevel(d, x, 3, t.cell - 1, h, down);
		if (down)
			fill(d, x + 2, 5, t.cell - 5, h - 4, w98[WActA].pixel);
		label(titlefont, (urg | urg >> SUBTAG) >> i & 1 ? urgscm
			: down || ((occ | occ >> SUBTAG) >> i & 1) ? textscm : dimscm,
			x, 3 + down, t.cell, h, 7, tags[i]);
	}
	XCopyArea(dpy, d, m->taskwin, drw->gc, 0, 0, m->ww, tbh, 0, 0);
}

static void
w98flush(void)
{
	Monitor *m;
	Client *c;

	for (m = mons; m; m = m->next) {
		for (c = m->clients; c; c = c->next)
			if (c->dirty && c->th && ISVISIBLE(c))
				drawframe(c);
		if (bardirty)
			drawbar(m);
		if (taskdirty)
			drawtask(m);
	}
	bardirty = taskdirty = 0;
}

/* stacking: every client stays below its taskbar, so menus and notifications, which are
 * mapped on top, are never covered by a raise */

static void
stackwin(Client *c)
{
	XWindowChanges wc = { .stack_mode = Below, .sibling = c->mon->taskwin };
	Client *f;

	for (f = c->mon->clients; f && !(f->isfullscreen && ISVISIBLE(f)); f = f->next);
	if (f)
		XRaiseWindow(dpy, c->win);
	else
		XConfigureWindow(dpy, c->win, CWSibling|CWStackMode, &wc);
	if (c->frame) {
		wc.sibling = c->win;
		XConfigureWindow(dpy, c->frame, CWSibling|CWStackMode, &wc);
	}
}

/* a dialog stays above the window it belongs to, whichever of the two was clicked */
static void
raiseclient(Client *c)
{
	Client *t;

	if (c->trans && (t = wintoclient(c->trans)) && t != c && t->mon == c->mon && ISVISIBLE(t))
		stackwin(t);
	stackwin(c);
	for (t = c->mon->clients; t; t = t->next)
		if (t != c && t->trans == c->win && ISVISIBLE(t))
			stackwin(t);
}

/* window states */

static void
updatenetstate(Client *c)
{
	Atom a[4];
	int n = 0;

	if (c->isfullscreen)
		a[n++] = netatom[NetWMFullscreen];
	if (c->snap == SnapAll) {
		a[n++] = netatom[NetWMMaxV];
		a[n++] = netatom[NetWMMaxH];
	}
	if (c->ismin)
		a[n++] = netatom[NetWMHidden];
	XChangeProperty(dpy, c->win, netatom[NetWMState], XA_ATOM, 32,
		PropModeReplace, (unsigned char *)a, n);
}

static int
startsmaximized(Client *c)
{
	unsigned long i, n, extra;
	unsigned char *p = NULL;
	Atom real;
	int format, found = 0;

	if (XGetWindowProperty(dpy, c->win, netatom[NetWMState], 0L, 16L, False, XA_ATOM,
			&real, &format, &n, &extra, &p) == Success && p) {
		for (i = 0; i < n && format == 32; i++)
			found |= ((Atom *)p)[i] == netatom[NetWMMaxV];
		XFree(p);
	}
	return found;
}

static void
setmin(Client *c, int on)
{
	Client *t;

	c->ismin = on;
	setclientstate(c, on ? IconicState : NormalState);
	updatenetstate(c);
	for (t = c->mon->clients; t; t = t->next)
		if (t != c && t->trans == c->win && t->ismin != on)
			setmin(t, on);
}

static void
minimizeclient(Client *c)
{
	Monitor *m = c->mon;

	setmin(c, 1);
	focus(NULL);
	arrange(m);
}

static void
activate(Client *c)
{
	if (c->ismin)
		setmin(c, 0);
	if (c->mon != selmon) {
		unfocus(selmon->sel, 1);
		selmon = c->mon;
	}
	focus(c);
	arrange(c->mon);
}

/* geometry */

static void
applysnap(Client *c)
{
	Monitor *m = c->mon;
	int left = c->snap & (SnapTL|SnapBL), right = c->snap & (SnapTR|SnapBR);
	int top = c->snap & (SnapTL|SnapTR), bottom = c->snap & (SnapBL|SnapBR);
	int x = left ? m->wx : m->wx + m->ww / 2, y = top ? m->wy : m->wy + m->wh / 2;
	int w = (right ? m->wx + m->ww : m->wx + m->ww / 2) - x - DECW(c);
	int h = (bottom ? m->wy + m->wh : m->wy + m->wh / 2) - y - DECH(c);

	if (x != c->x || y != c->y || w != c->w || h != c->h)
		resizeclient(c, x, y, w, h); /* no size hints: halves have to meet exactly */
}

static void
savenormal(Client *c)
{
	c->rx = c->x;
	c->ry = c->y;
	c->rw = c->w;
	c->rh = c->h;
}

static void
setsnap(Client *c, int snap)
{
	if (snap == c->snap || c->isfullscreen)
		return;
	if (!c->snap)
		savenormal(c);
	c->snap = snap;
	c->dirty = 1;
	updatenetstate(c);
	if (snap)
		applysnap(c);
	else if (c->rw)
		resizeclient(c, c->rx, c->ry, c->rw, c->rh);
}

static int
isfree(Client *c)
{
	return c->isfloating || !c->mon->lt[c->mon->sellt]->arrange;
}

static void
togglemax(Client *c)
{
	if (isfree(c))
		setsnap(c, c->snap == SnapAll ? 0 : SnapAll);
	else /* a tiled window fills the screen through the monocle layout and back */
		setlayout(&(Arg){.v = &layouts[c->mon->lt[c->mon->sellt] == &layouts[2] ? 0 : 2]});
}

/* move the whole window into the work area of its monitor, as far as it fits */
static void
fitin(Client *c)
{
	Monitor *m = c->mon;

	c->x = MAX(m->wx, MIN(c->x, m->wx + m->ww - WIDTH(c)));
	c->y = MAX(m->wy, MIN(c->y, m->wy + m->wh - HEIGHT(c)));
	if (c->rw) {
		c->rx = MAX(m->wx, MIN(c->rx, m->wx + m->ww - c->rw - DECW(c)));
		c->ry = MAX(m->wy, MIN(c->ry, m->wy + m->wh - c->rh - DECH(c)));
	}
}

static void
shiftclient(Client *c, int dx, int dy)
{
	c->x += dx;
	c->y += dy;
	c->rx += dx;
	c->ry += dy;
}

/* first place of a new window: over its parent, where it asked to be, or in a cascade */
static void
placenew(Client *c)
{
	Monitor *m = c->mon;
	Client *p = c->trans ? wintoclient(c->trans) : NULL;
	XSizeHints size;
	long msize;
	int step = framepx + titleh;

	if (p) {
		c->x = p->x + (WIDTH(p) - WIDTH(c)) / 2;
		c->y = p->y + (HEIGHT(p) - HEIGHT(c)) / 2;
		return;
	}
	if (XGetWMNormalHints(dpy, c->win, &size, &msize) && size.flags & (USPosition|PPosition)
	&& (c->x || c->y) && c->x >= m->mx && c->x < m->mx + m->mw
	&& c->y >= m->my && c->y < m->my + m->mh)
		return;
	c->x = m->wx + step * (1 + m->cascade % 8);
	c->y = m->wy + step * (1 + m->cascade % 8);
	m->cascade++;
}

/* what a restart has to bring back on top of _DWM_TAGS, whose format okna-odtworz relies on */
static void
savewin98(Client *c)
{
	long v[] = { c->ismin, c->snap, c->x, c->y, c->w, c->h, c->rx, c->ry, c->rw, c->rh };

	XChangeProperty(dpy, c->win, dwmwin98, XA_CARDINAL, 32,
		PropModeReplace, (unsigned char *)v, LENGTH(v));
}

static int
restorewin98(Client *c)
{
	unsigned long n, extra;
	unsigned char *p = NULL;
	long *v;
	Atom real;
	int format, ok;

	if (XGetWindowProperty(dpy, c->win, dwmwin98, 0L, 10L, False, XA_CARDINAL,
			&real, &format, &n, &extra, &p) != Success || !p)
		return 0;
	v = (long *)p;
	if ((ok = n == 10 && format == 32 && v[4] > 0 && v[5] > 0)) {
		c->ismin = v[0] != 0;
		c->snap = v[1] & SnapAll;
		c->x = v[2];
		c->y = v[3];
		c->w = v[4];
		c->h = v[5];
		c->rx = v[6];
		c->ry = v[7];
		c->rw = MAX(v[8], 0);
		c->rh = MAX(v[9], 0);
	}
	XFree(p);
	return ok;
}

/* mouse */

static int
buttonheld(void)
{
	Window dw;
	int di;
	unsigned int mask = 0;

	XQueryPointer(dpy, root, &dw, &dw, &di, &di, &di, &di, &mask);
	return mask & (Button1Mask|Button2Mask|Button3Mask);
}

static void
showpreview(Monitor *m, Client *c, int snap)
{
	XSetWindowAttributes wa = { .override_redirect = True, .background_pixel = w98[WActA].pixel };
	XWindowChanges wc = { .stack_mode = Below, .sibling = c->frame ? c->frame : c->win };
	long opacity = 0x60000000; /* picom blends it; without a compositor it is plain */

	if (!snap) {
		if (preview)
			XUnmapWindow(dpy, preview);
		return;
	}
	if (!preview) {
		preview = XCreateWindow(dpy, root, 0, 0, 1, 1, 0, DefaultDepth(dpy, screen),
			CopyFromParent, DefaultVisual(dpy, screen), CWOverrideRedirect|CWBackPixel, &wa);
		XChangeProperty(dpy, preview, XInternAtom(dpy, "_NET_WM_WINDOW_OPACITY", False),
			XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&opacity, 1);
	}
	XMoveResizeWindow(dpy, preview,
		m->wx + (snap & (SnapTL|SnapBL) ? 0 : m->ww / 2),
		m->wy + (snap & (SnapTL|SnapTR) ? 0 : m->wh / 2),
		m->ww / (snap & (SnapTL|SnapBL) && snap & (SnapTR|SnapBR) ? 1 : 2),
		m->wh / (snap & (SnapTL|SnapTR) && snap & (SnapBL|SnapBR) ? 1 : 2));
	XConfigureWindow(dpy, preview, CWSibling|CWStackMode, &wc);
	XMapWindow(dpy, preview);
}

/* which part of the monitor a window dropped at this pointer position should take */
static int
snapzone(Monitor *m, int x, int y)
{
	int side = x <= m->mx + 1 ? SnapTL|SnapBL : x >= m->mx + m->mw - 2 ? SnapTR|SnapBR : 0;

	if (side && y < m->my + m->mh / 6)
		return side & (SnapTL|SnapTR);
	if (side && y > m->my + m->mh - m->mh / 6)
		return side & (SnapBL|SnapBR);
	return side ? side : y <= m->my + 1 ? SnapAll : 0;
}

/* like a real button: sunken while the pointer is on it, acts on release */
static int
trackbutton(Client *c, int hit)
{
	XEvent ev;
	int inside = 1, was = 0;

	if (XGrabPointer(dpy, c->frame, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
			None, None, CurrentTime) != GrabSuccess)
		return 0;
	do {
		if (inside != was) {
			c->down = inside ? hit : 0;
			drawframe(c);
			was = inside;
		}
		XMaskEvent(dpy, MOUSEMASK, &ev);
		if (ev.type == MotionNotify)
			inside = framehit(c, ev.xmotion.x, ev.xmotion.y) == hit;
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
	c->down = 0;
	c->dirty = 1;
	return inside;
}

static void
framepress(Client *c, XButtonEvent *ev)
{
	static Window lastwin;
	static Time last;
	static int lastx, lasty;
	int hit = framehit(c, ev->x, ev->y), mod = CLEANMASK(ev->state);

	focus(c);
	restack(selmon);
	if (mod == MODKEY && ev->button == Button3)
		resizemouse(&(Arg){0});
	else if (ev->button != Button1)
		return;
	else if (mod == MODKEY)
		movemouse(&(Arg){0});
	else if (hit >= HitMin) {
		w98flush();
		if (!trackbutton(c, hit))
			return;
		if (hit == HitMin)
			minimizeclient(c);
		else if (hit == HitMax)
			togglemax(c);
		else
			killclient(NULL);
	} else if (hit != HitTitle)
		resizemouse(&(Arg){.i = hit});
	else if (lastwin == c->frame && ev->time - last < 400
	&& abs(ev->x_root - lastx) < 4 && abs(ev->y_root - lasty) < 4) {
		last = 0;
		togglemax(c);
	} else {
		lastwin = c->frame;
		last = ev->time;
		lastx = ev->x_root;
		lasty = ev->y_root;
		movemouse(&(Arg){0});
	}
}

static void
taskpress(XButtonEvent *ev)
{
	Tasks t;
	Client *c;
	Arg arg = {0};
	int i;

	if (ev->button == Button4 || ev->button == Button5) {
		shiftdesk(&(Arg){.i = ev->button == Button4 ? -1 : +1});
		return;
	}
	tasklayout(selmon, &t);
	if (ev->x < t.start) {
		if (ev->button == Button1)
			startmenu(NULL);
	} else if (ev->x >= t.pager) {
		if ((i = (ev->x - t.pager) / t.cell) >= SUBTAG)
			return;
		arg.ui = 1 << i;
		if (ev->button == Button1)
			cycleview(&arg);
		else if (ev->button == Button3)
			tag(&arg);
	} else if (t.w && ev->x >= t.x0 && (i = (ev->x - t.x0) / t.w) < t.n) {
		c = t.c[i];
		if (ev->button == Button2)
			closeclient(c);
		else if (ev->button == Button1 && c == selmon->sel)
			minimizeclient(c);
		else if (ev->button == Button1)
			activate(c);
	}
}

/* key and button functions */

void
startmenu(const Arg *arg)
{
	(void)arg;
	spawn(&(Arg){.v = startcmd});
}

/* next desktop 1-9, leaving the N.1 layers to Mod+N */
void
shiftdesk(const Arg *arg)
{
	unsigned int shown = selmon->tagset[selmon->seltags];
	int i;

	for (i = 0; i < (int)SUBTAG - 1 && !((shown | shown >> SUBTAG) >> i & 1); i++);
	view(&(Arg){.ui = 1 << (i + arg->i + SUBTAG) % SUBTAG});
}

void
newdesk(const Arg *arg)
{
	unsigned int i, occ = 0;
	Client *c;

	(void)arg;
	for (c = selmon->clients; c; c = c->next)
		occ |= c->tags | c->tags >> SUBTAG;
	for (i = 0; i < SUBTAG; i++)
		if (!(occ >> i & 1)) {
			view(&(Arg){.ui = 1 << i});
			return;
		}
}

/* tagmon() that goes along, as Windows does; the pointer too, like focusmon() */
void
movemon(const Arg *arg)
{
	Client *c = selmon->sel;
	Monitor *m = selmon;

	tagmon(arg);
	if (!c || c->mon == m)
		return;
	activate(c);
	XWarpPointer(dpy, None, root, 0, 0, 0, 0, c->x + WIDTH(c) / 2, c->y + HEIGHT(c) / 2);
}

/* Mod+D: hide every window, press again to bring back exactly those. Tiled: dwm's Mod+D */
void
showdesktop(const Arg *arg)
{
	Client *c;
	unsigned int shown = selmon->tagset[selmon->seltags];
	int any = 0;

	if (selmon->lt[selmon->sellt]->arrange) {
		incnmaster(arg);
		return;
	}
	for (c = selmon->clients; c; c = c->next)
		any |= ISVISIBLE(c) != 0;
	for (c = selmon->clients; c; c = c->next) {
		if (any)
			c->bydesk = ISVISIBLE(c) != 0;
		if (c->bydesk && c->tags & shown) {
			setmin(c, any);
			c->bydesk = any;
		}
	}
	focus(NULL);
	arrange(selmon);
}

/* Mod+L: lock the screen; tiled: dwm's Mod+L */
void
lockscreen(const Arg *arg)
{
	if (selmon->lt[selmon->sellt]->arrange)
		setmfact(arg);
	else
		spawn(&(Arg){.v = lockcmd});
}

/* Mod+arrows as in Windows 10: 0 left, 1 right, 2 up, 3 down */
void
snapkey(const Arg *arg)
{
	Client *c = selmon->sel;
	int s, n;

	if (selmon->lt[selmon->sellt]->arrange && !(c && c->isfloating)) {
		if (arg->i < 2)
			focuscol(arg);
		else
			focusmon(&(Arg){.i = arg->i == 2 ? -1 : +1});
		return;
	}
	if (!c || c->isfullscreen)
		return;
	s = n = c->snap;
	if (arg->i == 0)
		n = s == (SnapTR|SnapBR) ? 0 : s == SnapTR ? SnapTL : s == SnapBR ? SnapBL
			: s == SnapTL || s == SnapBL ? s : SnapTL|SnapBL;
	else if (arg->i == 1)
		n = s == (SnapTL|SnapBL) ? 0 : s == SnapTL ? SnapTR : s == SnapBL ? SnapBR
			: s == SnapTR || s == SnapBR ? s : SnapTR|SnapBR;
	else if (arg->i == 2)
		n = s == (SnapTL|SnapBL) ? SnapTL : s == (SnapTR|SnapBR) ? SnapTR
			: s == SnapBL ? SnapTL|SnapBL : s == SnapBR ? SnapTR|SnapBR : SnapAll;
	else if (s == SnapAll)
		n = 0;
	else if (s == SnapTL || s == SnapTR)
		n = s == SnapTL ? SnapTL|SnapBL : SnapTR|SnapBR;
	else if (s == (SnapTL|SnapBL) || s == (SnapTR|SnapBR))
		n = s & (SnapBL|SnapBR);
	else {
		minimizeclient(c);
		return;
	}
	setsnap(c, n);
}

static void
drawtab(Client **list, int n, int sel, int w)
{
	int i, rh = taskfont->h + 12;

	fill(tabwin, 0, 0, w, n * rh + 12, w98[WFace].pixel);
	bevel(tabwin, 0, 0, w, n * rh + 12, 0);
	for (i = 0; i < n; i++) {
		fill(drw->drawable, 0, 0, w - 12, rh, w98[WFace].pixel);
		if (i == sel)
			gradient(0, 0, w - 12, rh, 1);
		label(i == sel ? titlefont : taskfont, i != sel && list[i]->ismin ? dimscm : textscm,
			0, 0, w - 20, rh, 10, list[i]->name);
		XCopyArea(dpy, drw->drawable, tabwin, drw->gc, 0, 0, w - 12, rh, 6, 6 + i * rh);
	}
}

/* Alt+Tab: most recent first, minimized windows included, acts when Alt is released */
void
alttab(const Arg *arg)
{
	XSetWindowAttributes wa = { .override_redirect = True };
	Client *c, *list[20];
	XEvent ev;
	KeySym k;
	Window dw;
	unsigned int mask = 0;
	int di, i, n = 0, w = MIN(560, selmon->ww - 40), h, done = 0;

	for (c = selmon->stack; c && n < (int)LENGTH(list); c = c->snext)
		if (c->tags & selmon->tagset[selmon->seltags])
			list[n++] = c;
	if (!n || XGrabKeyboard(dpy, root, True, GrabModeAsync, GrabModeAsync, CurrentTime) != GrabSuccess)
		return;
	i = selmon->sel ? (arg->i + n) % n : 0;
	h = n * (taskfont->h + 12) + 12;
	if (!tabwin)
		tabwin = XCreateWindow(dpy, root, 0, 0, 1, 1, 0, DefaultDepth(dpy, screen),
			CopyFromParent, DefaultVisual(dpy, screen), CWOverrideRedirect, &wa);
	XMoveResizeWindow(dpy, tabwin, selmon->wx + (selmon->ww - w) / 2,
		selmon->wy + (selmon->wh - h) / 2, w, h);
	XMapRaised(dpy, tabwin);
	drawtab(list, n, i, w);
	/* Alt may be up already: a quick tap swaps the two most recent windows */
	XQueryPointer(dpy, root, &dw, &dw, &di, &di, &di, &di, &mask);
	while (mask & Mod1Mask && !done) {
		XMaskEvent(dpy, KeyPressMask|KeyReleaseMask, &ev);
		k = XKeycodeToKeysym(dpy, ev.xkey.keycode, 0);
		if (ev.type == KeyRelease)
			done = k == XK_Alt_L || k == XK_Alt_R || k == XK_Meta_L;
		else if (k == XK_Escape)
			done = 2;
		else if (k == XK_Tab || k == XK_Down || k == XK_Up) {
			i = (i + (k == XK_Up || (k == XK_Tab && ev.xkey.state & ShiftMask) ? n - 1 : 1)) % n;
			drawtab(list, n, i, w);
		}
	}
	XUngrabKeyboard(dpy, CurrentTime);
	XUnmapWindow(dpy, tabwin);
	if (done != 2)
		activate(list[i]);
}
