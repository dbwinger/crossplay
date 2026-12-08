#!/bin/bash
# Regenerate LEARN's card cuts, src/apps_local/ui/fonts/card_serif_{12,16,22,32}.h.
#
#   ./tools_local/toybox/gen_card_fonts.sh
#
# Noto Serif (the reader's face, vendored under lib/EpdFont/builtinFonts/source)
# subset to Latin-1, Œ œ Ÿ, curly quotes, en/em dashes and the ellipsis, and
# converted at 1 bit for the reason gen_toybox_fonts.sh gives. Needs the
# fonttools and freetype-py Python packages. The outputs are committed; if a
# regeneration moves a metric, update the kCardSerif*Cut values in
# ToyboxTokens.h (verifyCutMetrics() logs any that disagree at boot).
set -euo pipefail
REPO="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/../.." && pwd)"
cd "$REPO"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
python3 -m fontTools.subset lib/EpdFont/builtinFonts/source/NotoSerif/NotoSerif-Regular.ttf \
  --unicodes="U+0020-007E,U+00A0-00FF,U+0152-0153,U+0178,U+2013-2014,U+2018-201E,U+2026" \
  --output-file="$WORK/serif-subset.ttf"
for size in 12 16 22 32; do
  out="src/apps_local/ui/fonts/card_serif_${size}.h"
  python3 lib/EpdFont/scripts/fontconvert.py "card_serif_${size}" "${size}" "$WORK/serif-subset.ttf" \
    --force-autohint 2>/dev/null | grep -v "extracted$" > "$out"
  sed -i -e "s| \* Command used: .*| * Command used: tools_local/toybox/gen_card_fonts.sh (fontconvert.py card_serif_${size} ${size} NotoSerif-Regular subset, --force-autohint)|" "$out"
  echo "wrote $out"
done
