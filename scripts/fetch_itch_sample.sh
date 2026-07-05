#!/usr/bin/env bash
set -euo pipefail

# NASDAQ publishes sample ITCH 5.0 files at:
#   https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/
# Names look like: 01302019.NASDAQ_ITCH50.gz (30 Jan 2019 full day).
# The archive requires no auth. Files are 3-8 GB compressed.
#
# Usage: scripts/fetch_itch_sample.sh <MMDDYYYY>
# Example: scripts/fetch_itch_sample.sh 01302019

if [ $# -ne 1 ]; then
    echo "usage: $0 <MMDDYYYY, e.g. 01302019>" >&2
    exit 2
fi

DATE="$1"
URL="https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/${DATE}.NASDAQ_ITCH50.gz"
DEST="tests/fixtures/${DATE}.NASDAQ_ITCH50"

echo "Downloading ${URL} ..."
curl -L -o "${DEST}.gz" "$URL"
gunzip -f "${DEST}.gz"
echo "Wrote ${DEST}"
