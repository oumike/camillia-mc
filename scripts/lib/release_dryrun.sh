# SPDX-License-Identifier: GPL-3.0-or-later
# shellcheck shell=bash
# --dry-run: print what a release would do, and change nothing. Read-only and
# offline: no gh, no model, no build, no fetch, no branch switch. Sourced by
# release.sh, which has already parsed the flags and loaded RELEASE_ENVS.

dry_run_main() {
    local version tag channel prev_tag branch env_name out_name sign_note

    echo "== Release dry run (nothing is changed) =="
    validate_release_targets || exit 1
    echo ""

    prev_tag="$(git tag --list 'v*' | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+(-alpha\.[0-9]+)?$' \
        | sort -V | tail -1)"
    if [[ -n "$VERSION_ARG" ]]; then
        version="${VERSION_ARG#v}"
    elif [[ "$prev_tag" =~ ^v([0-9]+)\.([0-9]+)\.([0-9]+)$ ]]; then
        version="${BASH_REMATCH[1]}.${BASH_REMATCH[2]}.$(( BASH_REMATCH[3] + 1 ))"
    else
        # No stable tag to bump: the first release is whatever VERSION says.
        version="$(tr -d '[:space:]' < VERSION)"
        version="${version#v}"
    fi
    if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?$ ]]; then
        echo "--version must look like 0.1.0 or 0.1.0-alpha.1 (got '${VERSION_ARG:-$version}')." >&2
        exit 1
    fi
    if [[ "$ALPHA" == true && "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
        version="${version}-alpha.1"
    fi
    if [[ "$ALPHA" == true && ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+-alpha\.[0-9]+$ ]]; then
        echo "Alpha version must look like 0.1.0-alpha.1 (got '$version')." >&2
        exit 1
    fi
    tag="v$version"
    channel="stable (GitHub release)"
    [[ "$ALPHA" == true ]] && channel="alpha (GitHub prerelease)"
    branch="$(git rev-parse --abbrev-ref HEAD)"

    echo "Branch:        $branch"
    echo "VERSION file:  $(tr -d '[:space:]' < VERSION)"
    echo "Latest tag:    ${prev_tag:-none}"
    echo "Would release: $tag ($channel)"
    if git tag | grep -qx "$tag"; then
        echo "               $tag already exists locally: a real run needs --force."
    fi
    if [[ -n "$PR_ARG" ]]; then
        echo "Pull request:  #$PR_ARG (merged into main before the release)"
    elif [[ "$ALPHA" == true ]]; then
        echo "Source:        $branch as it stands (alphas: main or alpha)"
    elif [[ "$FROM_MAIN" == true ]]; then
        echo "Source:        main as it stands"
    else
        echo "Source:        one ready pull request into main"
    fi
    if [[ -f "${OTA_SIGNING_KEY_FILE:-ota_signing_key.pem}" ]]; then
        sign_note="signing key present"
    else
        sign_note="no signing key here (the workflow uses the OTA_SIGNING_KEY secret)"
    fi
    echo "Signing:       $sign_note"
    echo ""
    echo "Would build:   ${RELEASE_ENVS[*]}"
    echo "Would publish:"
    for env_name in "${RELEASE_ENVS[@]}"; do
        out_name="$(env_out_name "$env_name")"
        echo "  $(basename "$(asset_factory "$out_name" "$tag")")   (merged factory image, 0x0)"
        echo "  $(basename "$(asset_ota "$out_name" "$tag")")   (OTA app image)"
        echo "  $(basename "$(asset_ota "$out_name" "$tag")").sig   (ECDSA P-256 signature)"
    done
    echo "  flash.sh"
    for env_name in "${RELEASE_ENVS[@]}"; do
        case "$env_name" in
            p4-amoled-*)
                echo "  $(basename "$(asset_hosted_c6)")   (T-Display P4 ESP32-C6 ESP-Hosted image)"
                echo "  flash-tdisplay-p4-c6.sh"
                break ;;
        esac
    done
    echo "Kept as a workflow artifact, not published:"
    for env_name in "${RELEASE_ENVS[@]}"; do
        echo "  $(basename "$(asset_elf "$(env_out_name "$env_name")" "$tag")")"
    done
    echo ""
    echo "Dry run only: nothing was committed, tagged, pushed or published."
    exit 0
}
