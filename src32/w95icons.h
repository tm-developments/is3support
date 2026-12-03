/* w95icons.h -- resource ids of the Windows 95 message-box icons
 * (owner decision 2026-11-14).  The icons themselves are third-party
 * (Microsoft's) and not in the public repo: `make icons W95ICONS=<dir>`
 * copies the owner's files into res/, and only then are they embedded
 * (w95icons.rc).  Without them the boxes keep Windows' own icons. */
#ifndef W95ICONS_H
#define W95ICONS_H

#define W95_ICO_ERROR       7811    /* MB_ICONHAND / MB_ICONERROR / MB_ICONSTOP */
#define W95_ICO_INFORMATION 7812    /* MB_ICONASTERISK / MB_ICONINFORMATION */
#define W95_ICO_QUESTION    7813    /* MB_ICONQUESTION */
#define W95_ICO_WARNING     7814    /* MB_ICONEXCLAMATION / MB_ICONWARNING */
#define W95_ICO_WINLOGO     7815    /* the flag, for windows with no icon (w98_windows.ico; w95_40.ico tried and reverted, owner 2026-11-17) */

#define W95_ICO_CANCEL      7816    /* the taskbar thumbnail's Cancel button (w2k_forbidden.ico, owner 2026-11-17) */

/* Windows 95 sounds (owner decision 2026-11-16, type WAVE, w95ui.c):
 * embedded only when res/ holds the owner's copies (make w95sounds;
 * Microsoft's, not in the public repo, NOTICE.txt).  Without them
 * Windows' own sounds play. */
#define W95_SND_CHORD       7821    /* CHORD.WAV: Asterisk, Exclamation, Critical Stop, Question */
#define W95_SND_DING        7822    /* DING.WAV: Default Beep */

#endif
