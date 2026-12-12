#!/bin/bash
# Derle, sonra akis testini kos; LogSofra satirlarini ozetle. Kullanim: Scripts/build_and_flow.sh <etiket> [akis bayraklari...]
# Ornek: Scripts/build_and_flow.sh s3 -SofraService=3
# Cikti: $TMPDIR/sofra_<etiket>.log (LogSofra satirlari), goruntuler Saved/Shots altinda kalir.
cd "$(dirname "$0")/.." || exit 1
TAG="$1"; shift
if [ "$TAG" != "nobuild" ] && [ -z "$SKIP_BUILD" ]; then
  cmd /c "Scripts\\build_editor.bat" > "$TMPDIR/sofra_build.log" 2>&1
  grep -E "error|Result:|EXIT" "$TMPDIR/sofra_build.log" | head -30
  grep -q "Result: Succeeded" "$TMPDIR/sofra_build.log" || { echo "DERLEME BASARISIZ"; exit 2; }
fi
cmd /c "Scripts\\run_flow_test.bat $*" > "$TMPDIR/flow_$TAG.out" 2>&1
grep -oE "LogSofra: .*" Saved/Logs/Sofra.log > "$TMPDIR/sofra_$TAG.log"
echo "LogSofra satiri: $(wc -l < "$TMPDIR/sofra_$TAG.log")"
grep -E "Modeller:|TEST BITTI|TEST ZAMAN|Error|YANDIN|IHLAL|Yalanci|Cift can|Final|Karanlik|Servis suresi|Goturulecek|Misafir goturuldu|TEST yalanci|TEST yanma|TEST el|TEST final|TEST karanlik" "$TMPDIR/sofra_$TAG.log" | cut -c1-220
