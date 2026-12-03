/* Harness: the push button's focus dots on a scaled display (focus_dots,
 * owner's 10 22H2 at 150 %, 2026-11-30) are DrawFocusRect's own at 100 %.
 * Build (from re/): gcc -std=c99 -Wall -I../src32 -o focusdots.exe focusdots_test.c -lgdi32 */
#include "w95box.c"
#include <stdio.h>
int main(void)
{
    HDC s = GetDC(NULL), a = CreateCompatibleDC(s), b = CreateCompatibleDC(s);
    RECT all, f;
    int bad = 0, n = 0, dots = 0, k, x, y;
    HBRUSH g = CreateSolidBrush(W95_FACE);
    SelectObject(a, CreateCompatibleBitmap(s, 100, 40));
    SelectObject(b, CreateCompatibleBitmap(s, 100, 40));
    SetRect(&all, 0, 0, 100, 40);
    for (k = 0; k < 4; k++) {
        FillRect(a, &all, g); FillRect(b, &all, g);
        SetRect(&f, 3 + (k & 1), 3, 72 + k, 20 + (k >> 1));
        SetTextColor(a, W95_BLACK); SetBkColor(a, W95_FACE);
        DrawFocusRect(a, &f);
        focus_dots(b, &f);
        for (y = 0; y < 40; y++) for (x = 0; x < 100; x++, n++) {
            if (GetPixel(b, x, y) == 0) dots++;
            if (GetPixel(a, x, y) != GetPixel(b, x, y) && !bad++)
                printf("     first difference %d,%d: %06lX, %06lX\n", x, y, GetPixel(a, x, y), GetPixel(b, x, y));
        }
    }
    printf("%s: %d of %d pixels differ, %d dots\n", bad || !dots ? "FAIL" : "PASSED", bad, n, dots);
    return bad || !dots;
}
