## Japanese, Chinese and Western languages (2027-01-01; engine 0.9.113, MkKit 0.22.0)

- **Editor and Mk tools**: Japanese, Simplified and Traditional Chinese, Spanish, French, German and Brazilian Portuguese beside English and Korean (machine translated, not yet checked by native speakers). A tool picks the system's language.
- **Japanese and Chinese characters** are drawn in the language's own forms: the tools take the system's font for that language first, and the sample games carry a small Noto Sans CJK subset with a font order per language in `theme.ui`.
- **Sample games**: their screens in all nine languages. New empty projects still start with English and Korean.
- **Manual**: the front page and "Getting started" in the seven new languages.
- **Only Korean has to be complete**: `check_strings.ps1` and the tools' string tests no longer fail when another language lags. `tools/translation_status.ps1` and MealKit-Docs `tools/build.py status` list what is behind.
