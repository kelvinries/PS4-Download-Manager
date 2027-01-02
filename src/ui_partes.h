/* What the newer TV looks share (ui_azul.h, ui_aurora.h): small maths, text in its place, and the list of what goes on the screen. Included
 * by them, after type.h. */
static inline float rsq(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
static inline float fab(float v) { return v < 0 ? -v : v; }
static inline float cl1(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static inline float box_d(float x, float y, float w, float h, float r)
{
    float qx = fab(x - w / 2) - (w / 2 - r), qy = fab(y - h / 2) - (h / 2 - r);
    if (qx > 0 && qy > 0) return rsq(qx * qx + qy * qy) - r;
    return (qx > qy ? qx : qy) - r;
}

/* one letter size: where it goes and how it looks. Left, or right, or in the middle of x */
static float put(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { return type_draw(c->px, c->pitch, UI_W, UI_H, x, y, s, face, size, sp, col); }
__attribute__((unused)) static void put_right(cv_t *c, float x, int y, const char *s, int face, int size, float sp, uint32_t col) { put(c, x - type_width(s, face, size, sp) + sp, y, s, face, size, sp, col); }

/* how far a point is from a line from a to b */
__attribute__((unused)) static float line_d(float x, float y, float ax, float ay, float bx, float by)
{
    float ux = bx - ax, uy = by - ay, px = x - ax, py = y - ay, f = cl1((ux * px + uy * py) / (ux * ux + uy * uy));
    px -= ux * f;
    py -= uy * f;
    return rsq(px * px + py * py);
}

static inline uint32_t noise(int x, int y)
{
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
    h = (h ^ h >> 13) * 1274126177u;
    return h >> 24;
}

static void fill_round(cv_t *c, int x, int y, int w, int h, float r, uint32_t col, int a)
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) blend(c, x + i, y + j, col, (int)(cl1(0.5f - box_d(i + 0.5f, j + 0.5f, w, h, r)) * a));
}

/* the one shown big: the first that runs, or the first of the list */
static int featured(const int *kind, int n)
{
    for (int i = 0; i < n; i++) if (kind[i] == 1) return i;
    return 0;
}

typedef struct { const char *name, *sub, *right; double frac; int kind, no_pct; } row_t;

/* the first part of "a  ·  b", with a capital letter; *rest is what follows */
static void first_part(const char *s, int lang, char *o, size_t size, const char **rest)
{
    const char *e = strstr(s, "  ·  ");
    int n = e ? (int)(e - s) : (int)strlen(s);
    *rest = e ? e + strlen("  ·  ") : "";
    if (lang == 2 && s[0] == 'i') snprintf(o, size, "İ%.*s", n - 1, s + 1);
    else {
        snprintf(o, size, "%.*s", n, s);
        if (o[0] >= 'a' && o[0] <= 'z') o[0] = (char)(o[0] - 32);
    }
}

/* 17100000000 -> "17.1" and "GB", with the comma where it is used */
static const char *amount(double v, int lang, char *o, size_t size)
{
    static const char *const U[] = { "B", "KB", "MB", "GB", "TB" };
    int u = 0;
    while (v >= 999.5 && u < 4) { v /= 1000; u++; }
    snprintf(o, size, u && v < 100 ? "%.1f" : "%.0f", v);
    for (char *q = o; lang && *q; q++) if (*q == '.') *q = ',';
    return U[u];
}

static void add(char *o, size_t n, const char *t)
{
    size_t k = strlen(o);
    if (t[0] && k < n) snprintf(o + k, n - k, "%s%s", k ? "  ·  " : "", t);
}

static void add_left(char *o, size_t n, long long eta, int lang)
{
    char t[40], b[64];
    if (eta < 0) return;
    fmt_time(eta, t, sizeof(t), lang == 1);
    snprintf(b, sizeof(b), lang == 1 ? "faltam %s" : lang == 2 ? "%s kaldı" : "%s left", t);
    add(o, n, b);
}

static void add_size(char *o, size_t n, long long done, long long size)
{
    char a[32], b[32], t[72];
    fmt_bytes((double)done, a, sizeof(a));
    fmt_bytes((double)size, b, sizeof(b));
    if (size > 0) snprintf(t, sizeof(t), "%s / %s", a, b);
    else snprintf(t, sizeof(t), "%s", a);
    add(o, n, t);
}

/* the text in up to max lines, LH apart; the last one is cut when there is more */
__attribute__((unused)) static void lines(cv_t *c, int x, int y, const char *s, int face, int size, int w, int max, int lh, uint32_t col)
{
    char b[256], t[260];
    for (; max > 1 && type_width(s, face, size, 0) > w; max--, y += lh) {
        const char *cut = NULL;
        for (const char *q = s; *q && q - s < (int)sizeof(b); q++)
            if (*q == ' ') { snprintf(b, sizeof(b), "%.*s", (int)(q - s), s); if (type_width(b, face, size, 0) > w) break; cut = q; }
        if (!cut) break;
        snprintf(b, sizeof(b), "%.*s", (int)(cut - s), s);
        put(c, x, y, b, face, size, 0, col);
        s = cut + 1;
    }
    put(c, x, y, type_fit(s, face, size, 0, w, t, sizeof(t)), face, size, 0, col);
}

/* what goes on the screen: the downloads, then the install, then the files' job; *rows: how many are downloads */
static int make_rows(const ui_state_t *s, row_t *row, char (*sub)[256], char (*right)[40], char *name, int *dls)
{
    char a[64];
    memset(row, 0, 5 * sizeof(*row));
    memset(sub, 0, 5 * 256);
    memset(right, 0, 5 * 40);
    int n = 0, rows = s->n_dl, room = 5 - (s->job_present ? 1 : 0) - (s->inst_present ? 1 : 0);
    if (rows > room) rows = room;
    for (int i = 0; i < rows; i++, n++) {
        const ui_dl_t *d = &s->dl[i];
        row_t *r = &row[n];
        r->name = d->name;
        r->frac = d->size > 0 ? (double)d->done / (double)d->size : 0;
        r->no_pct = d->size <= 0 && d->state != 4;
        fmt_bytes(d->speed, a, sizeof(a) - 3);
        strcat(a, "/s");
        switch (d->state) {
        case 0: r->kind = 1; snprintf(right[n], 40, "%.36s", a); add_size(sub[n], 256, d->done, d->size); if (d->size > 0) add_left(sub[n], 256, d->eta, s->lang); break;
        case 1: add(sub[n], 256, TX(s, S_QUEUED)); add_size(sub[n], 256, d->done, d->size); break;
        case 2: r->kind = 2; add(sub[n], 256, TX(s, S_PAUSED)); add_size(sub[n], 256, d->done, d->size); break;
        case 3: r->kind = 3; add(sub[n], 256, d->err[0] ? d->err : TX(s, S_FAILED)); if (d->err[0]) snprintf(right[n], 40, "%s", TX(s, S_FAILED)); break;
        case 4: r->kind = 4; r->frac = 1; add(sub[n], 256, TX(s, S_DONE)); if (d->size > 0) { fmt_bytes((double)d->size, a, sizeof(a)); add(sub[n], 256, a); } break;
        case 5: r->kind = 1; if (d->speed > 0) snprintf(right[n], 40, "%.36s", a); add(sub[n], 256, TX(s, S_TB_PREP)); add_left(sub[n], 256, d->eta, s->lang); break;
        default: r->frac = 0; r->no_pct = 1; add(sub[n], 256, TX(s, S_TB_ADD)); break;
        }
    }
    if (s->inst_present) {
        row_t *r = &row[n];
        r->name = s->inst_name;
        r->frac = s->inst_state == 1 || s->inst_state == 3 ? 1 : s->inst_pct / 100.0;
        r->kind = s->inst_state == 0 ? 1 : s->inst_state == 1 ? 4 : s->inst_state == 2 ? 3 : 2;
        if (s->inst_state == 3) {
            snprintf(name, 200, "%s  %s", TX(s, S_PW_WAIT), s->inst_name);
            r->name = name;
            r->frac = 0;
            r->no_pct = 1;
            add(sub[n], 256, TX(s, S_PW_HOW));
            if (s->inst_queued > 0) snprintf(right[n], 40, "+%d", s->inst_queued);
        } else {
            if (s->inst_state == 2) snprintf(sub[n], 256, "%s  0x%08X%s", TX(s, S_JOBFAIL), s->inst_err, inst_why(s->inst_err, s->lang));
            else add(sub[n], 256, TX(s, s->inst_state == 1 ? S_INSTALLED : S_INSTALLING));
            if (s->inst_state == 0) add_left(sub[n], 256, s->inst_eta, s->lang);
            if (s->inst_queued > 0) { snprintf(a, sizeof(a), TX(s, S_INST_QUEUE), s->inst_queued); add(sub[n], 256, a); }
        }
        n++;
    }
    if (s->job_present) {
        const char *op = !strcmp(s->job_op, "extract") ? TX(s, S_EXTRACT) : !strcmp(s->job_op, "copy") ? TX(s, S_COPY) : !strcmp(s->job_op, "move") ? TX(s, S_MOVE) : TX(s, S_DELETE);
        row_t *r = &row[n];
        r->kind = s->job_state == 0 ? 1 : s->job_state == 1 ? 4 : s->job_state == 2 ? 3 : 2;
        if (s->job_state) op = TX(s, s->job_state == 1 ? S_JOBDONE : s->job_state == 2 ? S_JOBFAIL : S_JOBCANCEL);
        r->name = s->job_cur;
        r->frac = s->job_total > 0 ? (double)s->job_done / (double)s->job_total : (s->job_state == 1 ? 1 : 0);
        add(sub[n], 256, op);
        if (s->job_total > 0 && strcmp(s->job_op, "delete")) {
            add_size(sub[n], 256, s->job_done, s->job_total);
            if (s->job_state == 0) add_left(sub[n], 256, s->job_eta, s->lang);
        }
        n++;
    }
    *dls = rows;
    return n;
}

/* what is wrong, or NULL */
static const char *warning(const ui_state_t *s)
{
    static const int dm_text[] = { [DL_DIAG_NO_IP] = S_DM_NO_IP, [DL_DIAG_NO_GOLDHEN] = S_DM_NO_GOLDHEN, [DL_DIAG_SEND_FAILED] = S_DM_SEND, [DL_DIAG_NOT_STARTED] = S_DM_NOT_STARTED,
                                   [DL_DIAG_STOPPED] = S_DM_STOPPED, [DL_DIAG_LATE] = S_DM_LATE, [DL_DIAG_NO_ELF] = S_DM_NO_ELF };
    return !s->have_ip ? TX(s, S_NOIP) : s->dm > DL_DIAG_OK && s->dm < (int)(sizeof(dm_text) / sizeof(dm_text[0])) ? TX(s, dm_text[s->dm]) : NULL;
}
