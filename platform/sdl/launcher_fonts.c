/* SPDX-License-Identifier: GPL-3.0-or-later
 * The launcher's fonts (lane P106 round 2), built into the thin host from RA2_LAUNCHER_ASSETS (yr/combined.cmake,
 * their SHA-256 checked there): Oxanium Bold and SemiBold (Severin Meyer, github.com/sevmeyer/oxanium) and IBM Plex
 * Sans and Mono Regular (IBM, github.com/IBM/plex), SIL Open Font License 1.1, unmodified (their licences:
 * packaging/licenses, the app's licenses folder). C23 #embed, found through --embed-dir. */
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wc23-extensions"
#endif

const unsigned char ra2_launcher_font_oxanium_bold[] = {
#embed "Oxanium-Bold.ttf"
};
const unsigned char ra2_launcher_font_oxanium_semibold[] = {
#embed "Oxanium-SemiBold.ttf"
};
const unsigned char ra2_launcher_font_plex_sans[] = {
#embed "IBMPlexSans-Regular.ttf"
};
const unsigned char ra2_launcher_font_plex_mono[] = {
#embed "IBMPlexMono-Regular.ttf"
};
const unsigned int ra2_launcher_font_oxanium_bold_size = sizeof ra2_launcher_font_oxanium_bold;
const unsigned int ra2_launcher_font_oxanium_semibold_size = sizeof ra2_launcher_font_oxanium_semibold;
const unsigned int ra2_launcher_font_plex_sans_size = sizeof ra2_launcher_font_plex_sans;
const unsigned int ra2_launcher_font_plex_mono_size = sizeof ra2_launcher_font_plex_mono;
