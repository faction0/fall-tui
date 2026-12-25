#!/usr/bin/env bash
set -euo pipefail

for tool in git clang-format; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    printf 'Required tool not found: %s\n' "$tool" >&2
    exit 1
  fi
done

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "$script_dir/.." && pwd)
style_file="$script_dir/.clang-format"
cd -- "$repo_root"

git ls-files --cached --others --exclude-standard -z -- '*.cpp' '*.hpp' |
  while IFS= read -r -d '' file; do
    if git check-ignore --no-index -q -- "$file"; then
      continue
    else
      status=$?
      if [[ $status -ne 1 ]]; then
        printf 'git check-ignore failed for %s\n' "$file" >&2
        exit "$status"
      fi
    fi

    tmp=$(mktemp -- "${file}.XXXXXX")
    if ! cp -p -- "$file" "$tmp" || ! clang-format --style="file:$style_file" -- "$file" > "$tmp"; then
      rm -f -- "$tmp"
      printf 'Failed to format %s; original left unchanged\n' "$file" >&2
      exit 1
    fi
    if ! output_bytes=$(wc -c < "$tmp"); then
      rm -f -- "$tmp"
      printf 'Could not verify formatter output size for %s; original left unchanged\n' "$file" >&2
      exit 1
    fi
    if (( output_bytes < 10 )); then
      rm -f -- "$tmp"
      printf 'clang-format output for %s is under 10 bytes; original left unchanged\n' "$file" >&2
      exit 1
    fi
    if ! touch -- "$tmp" || ! mv -- "$tmp" "$file"; then
      rm -f -- "$tmp"
      printf 'Failed to replace %s with formatted output\n' "$file" >&2
      exit 1
    fi
  done
