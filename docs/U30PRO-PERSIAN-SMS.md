# U30 Pro Persian SMS display

## Scope

Fix Persian and Arabic-script SMS rendering on the native 240x240 LCD only. Keep LuCI, native menus, settings labels, SMS storage, SMS API/feed, and all non-SMS text unchanged.

The source SMS remains UTF-8 and is never rewritten. Any shaping, bidi reordering, or visual substitution happens in temporary display buffers while drawing the SMS detail overlay.

## Confirmed renderer constraints

- `u30pro_ui.c` includes `ui/font.h`, `ui/gfx.h`, and `ui/pages.h`.
- `gx_utf8()` decodes UTF-8, but `gx_text()` draws code points in logical order from left to right.
- `gx_glyph()` substitutes a square for missing glyphs.
- `wrap_text()` in `pages.h` measures individual Unicode code points and wraps before drawing.
- `ov_sms()` uses `wrap_text(FN16, s->text, 160)` and draws each line at x=40.
- The current font generator uses Noto Sans SC and Pillow BASIC layout. It does not shape Arabic and its current body character set does not include the Arabic Presentation Forms needed by a no-font-engine renderer.

## Implementation design

1. Add Arabic-script glyph coverage to the generated SMS body font, using a redistributable Arabic font with a verified license. Generate the contextual presentation-form glyphs at build time; do not add a font engine or font files to the router.
2. Add a small, isolated SMS text-layout module. It must:
   - decode UTF-8 safely;
   - apply Arabic joining rules for Arabic and Persian letters, including پ چ ژ گ ک ی;
   - preserve non-joining letters and combining marks;
   - apply bidirectional ordering to mixed Persian/Arabic, Latin runs, digits, punctuation, and spaces;
   - leave non-Arabic strings unchanged.
3. Wrap logical SMS text into lines using shaped advances, then reorder each completed line for visual display. Do not wrap an already visually reversed string.
4. Draw SMS lines right-aligned inside the existing 160-pixel text area. Keep the existing SMS overlay geometry, scrolling, title, timestamp, and controls.
5. Keep all new shaping/layout calls inside `ov_sms()`; do not change global `gx_text()`, `gx_text_w()`, `gx_fit()`, LuCI locale, or the SMS feed.

## Regression matrix

The host UI simulator and generated font must be checked with these cases before any device installation:

- Persian: `سلام دنیا`
- Persian-specific letters: `پ چ ژ گ ک ی`
- Arabic: `مرحبا بالعالم`
- Mixed direction: `سلام Ahmad`
- Mixed digits: `کد 12345`
- Phone number and punctuation: `شماره: +98 912 123 4567`
- Latin-only SMS: `Hello Ahmad 123!`
- Multi-line paragraph with spaces and explicit newline
- Empty SMS, malformed UTF-8, and a string containing combining marks

Expected: connected letters have correct contextual forms; RTL runs read right-to-left; Latin and numeric runs retain their normal order; wrapping does not split UTF-8 sequences or detach combining marks; Latin-only messages render exactly as before; no other UI page changes.

## Safety and release gates

- No changes to the running router during development.
- No changes to the main branch.
- No merge or pull request without separate approval.
- Build and host-simulator checks must pass before producing a device package.
- Device installation and reboot require separate, explicit approval.
