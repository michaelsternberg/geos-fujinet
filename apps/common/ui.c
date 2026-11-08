/*
 * FujiNet for GEOS: shared screen pieces (see ui.h)
 */

#include <geos.h>
#include <string.h>
#include <stdio.h>
#include "ui.h"
#include "fujinet.h"

#define BG_PATTERN 2    /* DeskTop's background */

static struct window r;
unsigned ui_width(const char *s);

static void rect(unsigned char top, unsigned char bot, unsigned left, unsigned right)
{
    r.top = top;
    r.bot = bot;
    r.left = left;
    r.right = right;
    InitDrawWindow(&r);
}

void ui_background(void)
{
    SetPattern(BG_PATTERN);
    rect(UI_MENU_H + 1, 199, 0, 319);
    Rectangle();
}

void ui_clear(struct window *w)
{
    SetPattern(0);
    rect(w->top + 13, w->bot - 1, w->left + 1, w->right - 1);
    Rectangle();
}

unsigned char ui_window(struct window *w, const char *title)
{
    unsigned width;

    SetPattern(0);
    rect(w->top, w->bot, w->left, w->right);
    Rectangle();
    FrameRectangle(0xff);
    /* title bar: horizontal lines as DeskTop's windows, the title on white */
    SetPattern(9);
    rect(w->top + 2, w->top + 10, w->left + 2, w->right - 2);
    Rectangle();
    rect(w->top + 12, w->top + 12, w->left, w->right);
    FrameRectangle(0xff);
    width = ui_width(title) + strlen(title) + 16;     /* bold: a pixel more per character */
    SetPattern(0);
    rect(w->top + 2, w->top + 10, (w->left + w->right - width) / 2, (w->left + w->right + width) / 2);
    Rectangle();
    PutString(CBOLDON, 0, 0);
    ui_text(title, w->top + 9, (w->left + w->right - width) / 2 + 8);
    PutString(CPLAINTEXT, 0, 0);
    return w->top + 13 + 9;
}

/* the font for text: the system font, or one an app gives (its ASCII the same, more characters from 128) */
static struct fontdesc *textFont;

void ui_font(struct fontdesc *font)
{
    textFont = font;
}

/* before text is measured or drawn: GEOS sets the system font again for its menus and dialog boxes */
static void useFont(void)
{
    if (textFont)
        LoadCharSet(textFont);
    else
        UseSystemFont();
}

void ui_text(const char *s, unsigned char y, unsigned x)
{
    useFont();
    PutString((char *)s, y, x);
}

/* width of a character in the system font, bold one pixel wider; style codes have none */
static unsigned char bold;

static unsigned char charWidth(char c)
{
    if ((unsigned char)c < 32) {
        if (c == BOLDON)
            bold = 1;
        else if (c == PLAINTEXT)
            bold = 0;
        return 0;
    }
    return GetCharWidth(c) + bold;
}

void ui_text_fit(const char *s, unsigned char y, unsigned x, unsigned width)
{
    static char buf[81];
    unsigned w = 0, dots;
    unsigned char n = 0;

    useFont();
    bold = 0;
    while (s[n] && n < 76) {
        w += charWidth(s[n]);
        if (w > width)
            break;
        buf[n] = s[n];
        ++n;
    }
    if (s[n] && n < 76) {
        /* cut: make room for the dots */
        dots = 3 * charWidth('.');
        while (n && w + dots > width) {
            --n;
            w -= charWidth(s[n]);
        }
        buf[n++] = '.';
        buf[n++] = '.';
        buf[n++] = '.';
    }
    buf[n++] = PLAINTEXT;
    buf[n] = 0;
    PutString(buf, y, x);
}

unsigned char ui_wrap(const char *s, unsigned char y, unsigned x, unsigned width, unsigned char step,
                      unsigned char maxlines)
{
    static char line[81];
    unsigned char lines = 0, n, lastSpace;
    unsigned w;

    useFont();
    bold = 0;
    while (*s && lines < maxlines) {
        while (*s == ' ')
            ++s;
        n = 0;
        w = 0;
        lastSpace = 0;
        while (s[n] && n < 80) {
            w += charWidth(s[n]);
            if (w > width)
                break;
            if (s[n] == ' ')
                lastSpace = n;
            ++n;
        }
        if (s[n] && n < 80 && lastSpace)
            n = lastSpace;         /* break at the last space that fits */
        if (lines + 1 == maxlines && s[n]) {
            ui_text_fit(s, y, x, width);    /* the last line: cut with "..." */
            return lines + 1;
        }
        memcpy(line, s, n);
        line[n] = 0;
        PutString(line, y, x);
        s += n;
        y += step;
        ++lines;
    }
    PutString(CPLAINTEXT, 0, 0);
    return lines;
}

void ui_status(struct window *w, const char *s)
{
    unsigned width = 0;
    const char *p;

    SetPattern(0);
    rect(w->bot - 11, w->bot - 1, w->left + 1, w->right - 1);
    Rectangle();
    useFont();
    for (p = s; *p; ++p)
        width += GetCharWidth(*p);
    PutString((char *)s, w->bot - 3, (w->left + w->right - width) / 2);
}

static char errline[40];

void ui_error(const char *what)
{
    switch (fn_error) {
    case FN_NODRIVER:
        strcpy(errline, "Needs GEOS's FujiNet edition.");
        break;
    case FN_TIMEOUT:
        strcpy(errline, "FujiNet doesn't answer.");
        break;
    case FN_NAK:
        strcpy(errline, "FujiNet refused the command.");
        break;
    default:
        sprintf(errline, "FujiNet error %u.", fn_error);
    }
    DlgBoxOk((char *)what, errline);
}

void ui_message(const char *l1, const char *l2)
{
    DlgBoxOk((char *)l1, (char *)l2);
}

void ui_about(const char *name, const char *l2)
{
    static char l1[40];
    sprintf(l1, CBOLDON "%s" CPLAINTEXT, name);
    DlgBoxOk(l1, (char *)l2);
}

unsigned char ui_ask(const char *prompt, char *buf, unsigned char len)
{
    return DlgBoxGetString(buf, len, (char *)prompt, "") != CANCEL;
}

/* menus */

unsigned ui_width(const char *s)
{
    unsigned w = 0;
    useFont();
    bold = 0;
    for (; *s; ++s)
        w += charWidth(*s);
    return w;
}

void ui_menu_fit(struct menu *m)
{
    unsigned char i, n = m->number & 0x1f;
    unsigned w, max = 0, x;
    struct menu *sub;

    x = m->size.left;
    for (i = 0; i < n; ++i) {
        w = ui_width(m->items[i].name);
        x += w + 8;
        if (w > max)
            max = w;
    }
    if (m->number & VERTICAL) {
        m->size.right = m->size.left + max + 8;
        m->size.bot = m->size.top + n * 14 + 1;
    } else {
        m->size.right = x;
    }
    /* its submenus: below their item in a menu bar, to the right of it in a vertical menu; on the screen */
    x = m->size.left;
    for (i = 0; i < n; ++i) {
        if (m->items[i].type == SUB_MENU) {
            sub = (struct menu *)m->items[i].rest;
            if (m->number & VERTICAL) {
                sub->size.left = m->size.right;
                sub->size.top = m->size.top + i * 14;
            } else {
                sub->size.left = x;
                sub->size.top = m->size.bot;
            }
            ui_menu_fit(sub);
            if (sub->size.right > SC_PIX_WIDTH - 1) {
                w = sub->size.right - sub->size.left;
                sub->size.right = SC_PIX_WIDTH - 1;
                sub->size.left = SC_PIX_WIDTH - 1 - w;
            }
        }
        x += ui_width(m->items[i].name) + 8;
    }
}

void ui_menu_layout(struct menu *main)
{
    UseSystemFont();
    ui_menu_fit(main);
}

void ui_menu(struct menu *main)
{
    ui_menu_layout(main);
    DoMenu(main);
}

/* list */

void ui_list_init(ui_list *l, struct window *area)
{
    l->area = *area;
    l->rows = (area->bot - area->top + 1) / UI_LINE;
    l->count = 0;
    l->top = 0;
    l->sel = 0xff;
    l->draw = 0;
}

static unsigned textRight(ui_list *l);

static void row_rect(ui_list *l, unsigned char row)
{
    rect(l->area.top + row * UI_LINE, l->area.top + row * UI_LINE + UI_LINE - 1, l->area.left, textRight(l));
}

#define BAR_W 11     /* the scroll bar at the right, when the items don't fit */

static unsigned textRight(ui_list *l)
{
    return l->count > l->rows ? l->area.right - BAR_W : l->area.right;
}

static void arrow(unsigned char y, unsigned x, signed char dir)
{
    /* a small triangle, 7 wide and 4 high, pointing up (dir -1) or down (1) */
    unsigned char k;
    for (k = 0; k < 4; ++k)
        HorizontalLine(0xff, dir < 0 ? y + k : y + 3 - k, x + 3 - k, x + 3 + k);
}

static void drawBar(ui_list *l)
{
    unsigned x = l->area.right - BAR_W + 1;
    unsigned char h, pos, len;

    SetPattern(0);
    rect(l->area.top, l->area.bot, x, l->area.right);
    Rectangle();
    VerticalLine(0xff, l->area.top, l->area.bot, x);
    HorizontalLine(0xff, l->area.top + 9, x, l->area.right);
    HorizontalLine(0xff, l->area.bot - 9, x, l->area.right);
    arrow(l->area.top + 3, x + 2, -1);
    arrow(l->area.bot - 6, x + 2, 1);
    /* the thumb: where the shown rows are among all items */
    h = l->area.bot - l->area.top - 20;
    len = (unsigned)h * l->rows / l->count;
    if (len < 4)
        len = 4;
    pos = (unsigned)(h - len) * l->top / (l->count - l->rows);
    SetPattern(2);
    rect(l->area.top + 11 + pos, l->area.top + 9 + pos + len, x + 2, l->area.right - 1);
    Rectangle();
}

void ui_list_draw(ui_list *l)
{
    unsigned char i, n;
    unsigned right = textRight(l);

    SetPattern(0);
    rect(l->area.top, l->area.bot, l->area.left, right);
    Rectangle();
    for (i = 0; i < l->rows; ++i) {
        n = l->top + i;
        if (n >= l->count)
            break;
        if (l->draw)
            l->draw(n, l->area.top + i * UI_LINE + 7, l->area.left + 2, right - 2);
        else
            ui_text_fit(l->item(n), l->area.top + i * UI_LINE + 7, l->area.left + 2, right - l->area.left - 4);
        if (n == l->sel) {
            rect(l->area.top + i * UI_LINE, l->area.top + i * UI_LINE + UI_LINE - 1, l->area.left, right);
            InvertRectangle();
        }
    }
    if (l->count > l->rows)
        drawBar(l);
}

void ui_list_scroll(ui_list *l, signed char by)
{
    int t = (int)l->top + by;
    if (t > (int)l->count - (int)l->rows)
        t = (int)l->count - (int)l->rows;
    if (t < 0)
        t = 0;
    if (t != l->top) {
        l->top = (unsigned char)t;
        ui_list_draw(l);
    }
}

static void select(ui_list *l, unsigned char n)
{
    if (l->sel != 0xff && l->sel >= l->top && l->sel < l->top + l->rows) {
        row_rect(l, l->sel - l->top);
        InvertRectangle();
    }
    l->sel = n;
    if (n != 0xff) {
        if (n < l->top)
            ui_list_scroll(l, n - l->top);
        else if (n >= l->top + l->rows)
            ui_list_scroll(l, n - l->top - l->rows + 1);
        row_rect(l, n - l->top);
        InvertRectangle();
    }
    if (l->picked)
        l->picked(n);
}

unsigned char ui_list_click(ui_list *l)
{
    unsigned char row, n;

    if (mouseYPos < l->area.top || mouseYPos > l->area.bot || mouseXPos < l->area.left || mouseXPos > l->area.right)
        return 0;
    if (mouseXPos > textRight(l)) {
        /* scroll bar: arrows a row, above or below them a page */
        if (mouseYPos < l->area.top + 10)
            ui_list_scroll(l, -1);
        else if (mouseYPos > l->area.bot - 10)
            ui_list_scroll(l, 1);
        else if (mouseYPos < (l->area.top + l->area.bot) / 2)
            ui_list_scroll(l, -(signed char)(l->rows - 1));
        else
            ui_list_scroll(l, l->rows - 1);
        return 1;
    }
    row = (mouseYPos - l->area.top) / UI_LINE;
    n = l->top + row;
    if (n >= l->count)
        n = 0xff;
    if (n != 0xff && n == l->sel && dblClickCount) {
        if (l->opened)
            l->opened(n);
        return 1;
    }
    select(l, n);
    dblClickCount = 30;     /* a second click within half a second opens */
    return 1;
}

unsigned char ui_list_key(ui_list *l, char key)
{
    if (!l->count)
        return 0;
    switch (key) {
    case KEY_UP:
        select(l, l->sel == 0xff || l->sel == 0 ? 0 : l->sel - 1);
        return 1;
    case KEY_DOWN:
        select(l, l->sel == 0xff ? 0 : (l->sel + 1 < l->count ? l->sel + 1 : l->sel));
        return 1;
    case CR:
        if (l->sel != 0xff && l->opened)
            l->opened(l->sel);
        return 1;
    }
    return 0;
}

/* text scrap: "Text  Scrap", class "Text  Scrap V1.1", a length word then the text */

static struct fileheader scraphdr;
static const char scrapName[] = "Text  Scrap";

unsigned char ui_put_text_scrap(const char *text, unsigned len)
{
    static char data[1024];
    unsigned n = len < sizeof(data) - 6 ? len : sizeof(data) - 6;

    /* the text starts with the font: NEWCARDSET, system font (ID 0, 9 point), plain */
    data[0] = (n + 4) & 0xff;
    data[1] = (n + 4) >> 8;
    data[2] = NEWCARDSET;
    data[3] = 9;
    data[4] = 0;
    data[5] = 0;
    memcpy(data + 6, text, n);
    DeleteFile(scrapName);
    memset(&scraphdr, 0, sizeof(scraphdr));
    scraphdr.n_block.track = (unsigned)scrapName & 0xff;
    scraphdr.n_block.sector = (unsigned)scrapName >> 8;
    scraphdr.icon_desc[0] = 0x83;
    scraphdr.icon_desc[1] = 21;
    scraphdr.icon_desc[2] = 63 | 0x80;
    scraphdr.dostype = 0x83;
    scraphdr.type = SYSTEM;
    scraphdr.structure = SEQUENTIAL;
    scraphdr.load_address = (unsigned)data;
    scraphdr.end_address = (unsigned)data + n + 6;
    strcpy(scraphdr.class_name, "Text  Scrap V1.1");
    return SaveFile(0, &scraphdr);
}
