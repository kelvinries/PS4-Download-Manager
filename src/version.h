#ifndef VERSION_H
#define VERSION_H

#define PSDM_NAME    "PS4 Download Manager"
/* Test builds pass their own label and number (make VERSION=... BUILD_NUM=...) */
#ifndef PSDM_VERSION
#define PSDM_VERSION "0.16.63"
#endif
#ifndef PSDM_BUILD
#define PSDM_BUILD   269
#endif

/* The update notice (0.16.43, src/update.h): the GitHub repository ("owner/repo") whose releases carry new versions.
 * "" turns the notice off. See docs/ATUALIZACOES.md for how a release is published. */
#ifndef PSDM_UPDATE_REPO
#define PSDM_UPDATE_REPO "kelvinries/PS4-Download-Manager"
#endif
/* This app's title id: the daemon only installs an update whose pkg carries the same one */
#ifndef PSDM_TITLE_ID
#define PSDM_TITLE_ID "BREW00084"
#endif

/* Not 8095 (Dump Forge), 8105 (OmniPad), 8090 (HearBridge) nor 8120 (BlueBird) */
#define PSDM_PORT    8130
/* The background service's page, to look at with the app closed (view.c; also in web/index.html). 8131 is probe.c */
#define PSDM_VIEW_PORT 8132

#endif /* VERSION_H */
