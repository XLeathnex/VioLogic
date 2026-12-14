#!/bin/sh
# Opt-in safeguard for local commits made by the repository owner.
set -eu
expected='XLeathnex <195553725+XLeathnex@users.noreply.github.com>'
check_ident() {
  case "$1" in
    "$expected "*) ;;
    *) echo "Git-Identität weicht von @XLeathnex ab. Vorgang abgebrochen." >&2; exit 1 ;;
  esac
}
case "${0##*/}" in
  pre-commit|pre-merge-commit)
    check_ident "$(git var GIT_AUTHOR_IDENT)"
    check_ident "$(git var GIT_COMMITTER_IDENT)"
    exit 0 ;;
  pre-push)
    check_ident "$(git var GIT_COMMITTER_IDENT)"
    while read -r local_ref tip remote_ref previous; do
      case "$local_ref" in refs/heads/*) ;; *) continue ;; esac
      if git cat-file -e "$previous^{commit}" 2>/dev/null; then
        revisions=$(git rev-list "$previous..$tip")
      else
        revisions=$(git rev-list "$tip" --not --remotes=origin)
      fi
      for revision in $revisions; do
        check_ident "$(git show -s --format='%an <%ae> %at' "$revision")"
        check_ident "$(git show -s --format='%cn <%ce> %ct' "$revision")"
      done
    done
    exit 0 ;;
esac
test "${1:-}" = --install || { echo "Aufruf: $0 --install" >&2; exit 2; }
test "$(gh api user --jq '.id')" = 195553725 || { echo "Bitte das aktive GitHub-Konto prüfen." >&2; exit 1; }
case "$(git remote get-url origin)" in
  https://github.com/XLeathnex/VioLogic.git|https://github.com/XLeathnex/VirtualLogic.git|git@github.com:XLeathnex/VioLogic.git|git@github.com:XLeathnex/VirtualLogic.git) ;;
  *) echo "Unerwartetes Ziel für origin." >&2; exit 1 ;;
esac
if git config --get core.hooksPath >/dev/null; then
  echo "Es existiert bereits ein eigener Hook-Pfad." >&2; exit 1
fi
hooks=$(git rev-parse --git-path hooks)
mkdir -p "$hooks"
for name in pre-commit pre-merge-commit pre-push; do
  if test -e "$hooks/$name" && ! cmp -s "$0" "$hooks/$name"; then
    echo "Bestehender Hook $name bleibt erhalten." >&2; exit 1
  fi
done
git config --local user.name XLeathnex
git config --local user.email 195553725+XLeathnex@users.noreply.github.com
git config --local user.useConfigOnly true
for name in pre-commit pre-merge-commit pre-push; do
  cp "$0" "$hooks/$name"
  chmod +x "$hooks/$name"
done
"$hooks/pre-commit"
