#!/usr/bin/env bash
# Validate every board config in this directory tree.
#
# Board configs are firmware/esphome/<board>/<config>.yaml. Everything
# under packages/ is a building block that is not valid on its own, and
# legacy/ holds superseded configs that are kept for reference only -
# both are skipped here and in CI.
#
# Usage: ./validate-all.sh            (uses .venv/bin/esphome)
#        ESPHOME=esphome ./validate-all.sh
set -uo pipefail

cd "$(dirname "$0")"
ESPHOME="${ESPHOME:-.venv/bin/esphome}"

if [ ! -x "$ESPHOME" ] && ! command -v "$ESPHOME" >/dev/null 2>&1; then
  echo "No ESPHome found at '$ESPHOME'." >&2
  echo "Run the \"ESPHome: Set Up venv\" task, or:" >&2
  echo "  python3 -m venv .venv && .venv/bin/pip install -r requirements.txt" >&2
  exit 2
fi

if [ ! -f secrets.yaml ]; then
  echo "No secrets.yaml - creating one from secrets.yaml.example (validation only needs it to exist)."
  cp secrets.yaml.example secrets.yaml
fi

configs=$(find . -mindepth 2 -maxdepth 2 -name '*.yaml' -type f \
  -not -path './packages/*' \
  -not -path './legacy/*' \
  -not -path './.*' \
  -not -name 'secrets.yaml' | sort)

failed=0
for config in $configs; do
  if "$ESPHOME" config "$config" >/tmp/esphome-validate.$$ 2>&1; then
    echo "  OK    $config"
  else
    echo "  FAIL  $config"
    sed 's/^/        /' /tmp/esphome-validate.$$
    failed=1
  fi
done
rm -f /tmp/esphome-validate.$$

if [ "$failed" -ne 0 ]; then
  echo
  echo "At least one config failed to validate."
  exit 1
fi
echo
echo "All configs valid."
