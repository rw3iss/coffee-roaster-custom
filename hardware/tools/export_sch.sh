#!/usr/bin/env bash
# Regenerate exports (ERC report, PDF, netlist, BOM) from a KiCad schematic.
# Usage: ./export_sch.sh [project]   (default: roaster-controller; also: roaster-lite)
set -euo pipefail
P=${1:-roaster-controller}
cd "$(dirname "$0")/../$P"
S=$P.kicad_sch
kicad-cli sch erc --severity-all -o erc-report.txt "$S" | tail -1
kicad-cli sch export pdf -o $P.pdf "$S" >/dev/null
kicad-cli sch export netlist -o $P.net "$S" >/dev/null
kicad-cli sch export bom --fields 'Reference,Value,Footprint,MPN,Manufacturer,LCSC,${QUANTITY}' \
  --labels 'Refs,Value,Footprint,MPN,Manufacturer,LCSC,Qty' --group-by 'Value,Footprint,MPN' \
  --ref-range-delimiter '' -o $P-bom.csv "$S" >/dev/null
rm -f $P.kicad_prl
echo "exports done"
