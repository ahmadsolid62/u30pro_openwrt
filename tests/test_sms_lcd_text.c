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
    assert(strstr(out, "\xD8\x8C") != NULL);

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

    /* Realistic mixed SMS content: preserve Latin/number runs and punctuation. */
    assert(sms_visual_line("سلام، کد ورود 482913 است.", out, sizeof out) > 0);
    assert(strstr(out, "482913") != NULL);
    assert(sms_visual_line("لینک: https://example.com/a1?q=2", out, sizeof out) > 0);
    assert(strstr(out, "https://example.com/a1?q=2") != NULL);
    assert(sms_visual_line("تماس: +49 151 23456789", out, sizeof out) > 0);
    assert(strstr(out, "+49 151 23456789") != NULL);
    assert(sms_visual_line("(سلام) - test@example.com", out, sizeof out) > 0);
    assert(strstr(out, "test@example.com") != NULL);

    /* U+06DD and U+06DE are symbols, not combining marks. Keep them. */
    assert(sms_visual_line("سلام\xD8\x9D", out, sizeof out) > 0);
    assert(strstr(out, "\xD8\x9D") != NULL);
    assert(sms_visual_line("سلام\xD8\x9E", out, sizeof out) > 0);
    assert(strstr(out, "\xD8\x9E") != NULL);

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
