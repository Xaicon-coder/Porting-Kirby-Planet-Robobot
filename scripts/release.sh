#!/usr/bin/env bash
# PlanetPort - native iOS frontend for the Azahar 3DS emulator core.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.
#
# Versioned releases (used by .github/workflows/build-ios.yml, needs gh and GITHUB_* variables):
#
#   bash scripts/release.sh check 1.0                  validate before the long build
#   bash scripts/release.sh draft 1.0 PlanetPort.ipa   create the draft release v1.0
#
# Only drafts are ever replaced: a published version is never touched.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
fail() { echo "error: $*" >&2; exit 1; }

COMMAND="${1:-}"
VERSION="${2:-}"
TAG="v$VERSION"
NOTES="$ROOT/docs/releases/$TAG.md"

check() {
    [[ "$VERSION" =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]] || fail "'$VERSION' is not a version such as 1.0 or 1.0.1"
    [[ "${GITHUB_REF:-}" == "refs/heads/main" ]] || fail "versions are released from main only"
    local app_version
    app_version="$(sed -n 's/^ *MARKETING_VERSION: *"\(.*\)".*/\1/p' "$ROOT/App/project.yml")"
    [[ "$app_version" == "$VERSION" ]] \
        || fail "MARKETING_VERSION in App/project.yml is '$app_version', not '$VERSION'"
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
    check)
        check
        echo "==> $TAG can be released"
        ;;
    draft)
        IPA="${3:-}"
        [[ -f "$IPA" ]] || fail "IPA not found: '$IPA'"
        check
        if [[ $DRAFT_EXISTS -eq 1 ]]; then
            echo "==> Replacing the existing draft $TAG"
            gh release delete "$TAG" --yes
        fi
        WORK="$(mktemp -d)"
        cp "$IPA" "$WORK/PlanetPort-$VERSION.ipa"
        gh release create "$TAG" "$WORK/PlanetPort-$VERSION.ipa" --draft \
            --target "$GITHUB_SHA" --title "PlanetPort $VERSION" --notes-file "$NOTES"
        echo "==> Draft $TAG ready: publish it from the Releases page"
        ;;
    *)
        fail "usage: $0 check VERSION | draft VERSION IPA"
        ;;
esac
