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
   - apply contextual Arabic joining forms for the common Arabic and Persian alphabet, including پ چ ژ گ ک ی;
   - treat ZWNJ as an invisible joining boundary and keep combining marks attached to their base cluster;
   - preserve Latin and numeric runs in their normal left-to-right order within an RTL line;
   - leave Latin-only strings unchanged. This is a deliberately bounded SMS bidi implementation, not a claim of full Unicode UAX #9 coverage.
3. Wrap the original logical SMS text first using base Arabic/Persian glyph metrics. Then shape and reorder each completed line for visual display; never wrap an already visually reordered string.
4. Draw RTL lines right-aligned inside the existing 160-pixel text area and keep Latin-only lines left-aligned. Keep the existing SMS overlay geometry, scrolling, title, timestamp, and controls.
5. Keep all new shaping/layout calls inside the SMS overlay path; do not change global `gx_text()`, `gx_text_w()`, `gx_fit()`, LuCI locale, or the SMS feed.

## Regression matrix

The SMS text helper and generated font must be checked with these cases before any device installation:

- Persian: `سلام دنیا`
- Persian-specific letters: `پ چ ژ گ ک ی`
- Arabic: `مرحبا بالعالم`
- Mixed direction: `سلام Ahmad`
- Mixed digits: `کد 12345`
- Phone number and punctuation: `شماره: +98 912 123 4567`
- Arabic punctuation as neutral characters: `مرحبا، أحمد` and `؛؟`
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

## Current branch implementation status

The SMS-only C helper (`tools/ui/sms_text.h`) and the SMS overlay integration are present on `fix/u30pro-persian-sms-display`. The font generator now includes base Arabic/Persian glyphs as well as presentation forms, and `build_ui.py` accepts `--font` and `--arabic-font` so the final panel build can bake that coverage into `tools/ui/font.h`. A host C regression test now covers joining, Persian-specific letters, ZWNJ, combining marks, mixed Latin/numeric runs, punctuation, and truncated UTF-8. The branch workflow now performs pinned-font retrieval, bitmap-font generation, the SMS-only C regression tests, a host compile of the complete native LCD UI, and required Arabic/Persian glyph-coverage checks. The previous AArch64 build step was removed from this focused workflow because `build_ui.py` depends on the repository's cached Zig toolchain and OpenWrt ubus/ubox/uci sysroot; those prerequisites were not provisioned by the initial workflow. AArch64 packaging remains a separate release gate. GitHub has not reported a workflow run for the commits created through this integration, so these checks are configured but not yet verified as executed. No physical-LCD validation has been performed; do not install this work yet.
