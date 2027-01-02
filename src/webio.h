#ifndef WEBIO_H
#define WEBIO_H
/* The small HTTP pieces shared by the app's page (web.c) and the background service's (view.c). */
#include "json.h"
#include <stddef.h>

int write_all(int fd, const void *buf, size_t len); /* 1 when all of it went out */
void respond(int fd, int code, const char *type, const char *extra, const void *body, size_t len);
void respond_json_x(int fd, int code, const char *extra, jb_t *b);
void respond_json(int fd, int code, jb_t *b);
/* The value of key in a query string, URL-decoded */
int query_get(const char *query, const char *key, char *out, size_t cap);
/* "Authorization: Basic ..." carries user:password in base64; the user name is not looked at */
int password_given(const char *head, char *pass, size_t n);
/* GET /api/pkg/icon: a PKG's icon from the cache the search fills (pkg.c): ?f=<16 hex>.png only */
void send_pkg_icon(int fd, const char *query, const char *extra);

/* GET /fontes/...: the letters a theme's page uses; 0 when it is not one of them */
int send_font(int fd, const char *target);

#endif /* WEBIO_H */
