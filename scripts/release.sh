#!/usr/bin/env bash
# PlanetPort - native iOS frontend for the Azahar 3DS emulator core.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
#
# Versioned releases (used by the build workflows, needs gh and GITHUB_* variables):
#
#   bash scripts/release.sh check 1.0                  validate before the long build
#   bash scripts/release.sh draft 1.0 PlanetPort.ipa   create the draft release v1.0
#   bash scripts/release.sh check-windows 1.0
#   bash scripts/release.sh draft-windows 1.0 PlanetPort-windows.zip
#                                                      the same for the release windows-v1.0
#
# The Windows program updates itself from the published windows-vX.Y releases: it looks for an
# asset with exactly the name PlanetPort-windows.zip (ports/qt/planetport/updater.cpp).
# Only drafts are ever replaced: a published version is never touched.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
fail() { echo "error: $*" >&2; exit 1; }

COMMAND="${1:-}"
VERSION="${2:-}"
if [[ "$COMMAND" == *-windows ]]; then TAG="windows-v$VERSION"; else TAG="v$VERSION"; fi
NOTES="$ROOT/docs/releases/$TAG.md"

check() {
    [[ "$VERSION" =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || fail "'$VERSION' is not a version such as 1.0 or 1.0.1"
    [[ "${GITHUB_REF:-}" == "refs/heads/main" ]] || fail "versions are released from main only"
    local source_version
    if [[ "$TAG" == windows-* ]]; then
        source_version="$(tr -d '[:space:]' <"$ROOT/ports/windows/VERSION")"
        [[ "$source_version" == "$VERSION" ]] \
            || fail "ports/windows/VERSION is '$source_version', not '$VERSION'"
    else
        source_version="$(sed -n 's/^ *MARKETING_VERSION: *"\(.*\)".*/\1/p' "$ROOT/App/project.yml")"
        [[ "$source_version" == "$VERSION" ]] \
            || fail "MARKETING_VERSION in App/project.yml is '$source_version', not '$VERSION'"
    fi
    [[ -s "$NOTES" ]] || fail "missing release notes: docs/releases/$TAG.md"

    # Listing (instead of viewing one tag) makes an API failure stop the script, rather than
    # look like "no such release".
    local releases
    releases="$(gh release list --limit 1000 --json tagName,isDraft \
        --jq '.[] | "\(.tagName) \(.isDraft)"')"
    if grep -qxF "$TAG false" <<<"$releases"; then
        fail "$TAG is already published: choose a new version"
    fi
    if grep -qxF "$TAG true" <<<"$releases"; then DRAFT_EXISTS=1; else DRAFT_EXISTS=0; fi
}

case "$COMMAND" in
    check | check-windows)
        check
        echo "==> $TAG can be released"
        ;;
    draft | draft-windows)
        FILE="${3:-}"
        [[ -f "$FILE" ]] || fail "file not found: '$FILE'"
        check
        if [[ $DRAFT_EXISTS -eq 1 ]]; then
            echo "==> Replacing the existing draft $TAG"
            gh release delete "$TAG" --yes
        fi
        WORK="$(mktemp -d)"
        if [[ "$TAG" == windows-* ]]; then
            ASSET="$WORK/PlanetPort-windows.zip"
            # The iPhone release stays the one that GitHub shows as "Latest".
            OPTIONS=(--title "PlanetPort $VERSION per Windows" --latest=false)
        else
            ASSET="$WORK/PlanetPort-$VERSION.ipa"
            OPTIONS=(--title "PlanetPort $VERSION")
        fi
        cp "$FILE" "$ASSET"
        gh release create "$TAG" "$ASSET" --draft \
            --target "$GITHUB_SHA" "${OPTIONS[@]}" --notes-file "$NOTES"
        echo "==> Draft $TAG ready: publish it from the Releases page"
        ;;
    *)
        fail "usage: $0 check[-windows] VERSION | draft[-windows] VERSION FILE"
        ;;
esac
