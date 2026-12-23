#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "devices/u30pro/native/tools/ui/sms_text.h"

int main(void)
{
    char out[256];

    assert(sms_visual_line("سلام", out, sizeof out) > 0);
    assert(strcmp(out, u8"\uFEE1\uFE8E\uFEE0\uFEB3") == 0);

    assert(sms_visual_line("Hello Ahmad 123!", out, sizeof out) > 0);
    assert(strcmp(out, "Hello Ahmad 123!") == 0);
    assert(!sms_line_has_rtl("Hello Ahmad 123!"));

    assert(sms_visual_line("سلام Ahmad 123", out, sizeof out) > 0);
    assert(strncmp(out, "Ahmad 123", 9) == 0);
    assert(sms_line_has_rtl("سلام Ahmad 123"));

    assert(sms_visual_line("سلام 123!", out, sizeof out) > 0);
    assert(strncmp(out, "123!", 4) == 0);

    /* Arabic punctuation is neutral, not a strong RTL letter. */
    assert(!sms_line_has_rtl("،؛؟"));
    assert(sms_line_has_rtl("سلام،"));
    assert(sms_visual_line("مرحبا، أحمد", out, sizeof out) > 0);
    assert(strstr(out, "\\xD8\\x8C") != NULL);

    assert(sms_visual_line("سلام Ahmad 123!", out, sizeof out) > 0);
    assert(strncmp(out, "Ahmad 123!", 10) == 0);

    assert(sms_visual_line("ABC سلام XYZ", out, sizeof out) > 0);
    assert(strncmp(out, "XYZ", 3) == 0);
    assert(strstr(out, "ABC") != NULL);
    assert(strstr(out, "XYZ") < strstr(out, "ABC"));

    assert(sms_visual_line("پ چ ژ گ ک ی", out, sizeof out) > 0);
    assert(strchr(out, '?') == NULL);
    assert(strstr(out, "\xE2\x80\x8C") == NULL);

    assert(sms_visual_line("می\u200Cروم", out, sizeof out) > 0);
    assert(strstr(out, "\xE2\x80\x8C") == NULL);

    assert(sms_visual_line("سلامَ", out, sizeof out) > 0);
    assert(strstr(out, "\xD9\x8E") != NULL);

    {
        const char malformed2[] = { (char)0xD8, 0 };
        const char malformed3[] = { (char)0xE2, (char)0x82, 0 };
        const char malformed4[] = { (char)0xF0, (char)0x9F, (char)0x92, 0 };
        assert(sms_visual_line(malformed2, out, sizeof out) > 0);
        assert(strcmp(out, "?") == 0);
        assert(sms_visual_line(malformed3, out, sizeof out) > 0);
        assert(strcmp(out, "??") == 0);
        assert(sms_visual_line(malformed4, out, sizeof out) > 0);
        assert(strcmp(out, "???") == 0);
    }
    assert(sms_visual_line("سلام", out, 2) == 0);
    puts("SMS LCD shaping/bidi tests passed");
    return 0;
}
