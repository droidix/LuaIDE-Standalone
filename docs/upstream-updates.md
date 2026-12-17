# Updating the O3DE sources

A normal build uses the files in this repository. For an update, use a separate O3DE Git repository containing both the recorded commit and the candidate Git objects. A shallow clone may need additional history. Start from a clean working tree on a review branch.

## Audit and compare

```sh
python3 scripts/upstream.py --check
upstream=../o3de
base=$(cat docs/upstream-commit.txt)
next=$(git -C "$upstream" rev-parse 'HEAD^{commit}')
python3 scripts/upstream.py "$upstream" --ref "$base" --check
python3 scripts/upstream.py "$upstream" --ref "$next"
```

The first check needs no sibling. It checks paths, local digests, unresolved LFS pointers, duplicates and both derivative inventories. In a source archive it uses the recorded standalone list. In Git it includes new, non-ignored files. The optional repository comparison uses `git ls-tree`. An `upstream changed` or `upstream deleted` line identifies a pristine local copy. A `review` line flags a local adaptation in the same file. The tool also reports the current adaptation list unless `--check` is set. Candidate differences are review information. Use `scripts/report.py` against the recorded revision for a strict check of pinned blob IDs and baseline SHA-256 digests.

Compare the two upstream revisions' LuaIDE, framework and RemoteTools manifests as well. The path-based audit cannot discover a newly introduced dependency or infer the replacement for a removed file. Review packet XML and templates, reflection descriptors, Qt resource aliases, platform manifests and third-party versions together.

## Apply reviewed changes

Preserve the upstream directory structure. For a pristine text file, extract the candidate Git blob into a temporary file and inspect the diff. For a modified text file, do a three-way comparison. For example, after defining the variables above, run

```sh
file=Code/Tools/LuaIDE/Source/LUA/LUAEditorContext.cpp
work=$(mktemp -d)
git -C "$upstream" show "$base:$file" > "$work/base"
git -C "$upstream" show "$next:$file" > "$work/new"
git merge-file -p "$file" "$work/base" "$work/new" > "$work/merged"
git diff --no-index -- "$file" "$work/merged"
```

The commands leave the local file untouched. A merge conflict produces a nonzero exit status. A diff also exits with status 1 when files differ. Resolve any conflicts and review the temporary result before copying it over the local file. Use the source column for the license rename.

For LFS resources, obtain the resolved file from a checkout of the candidate revision with Git LFS enabled. Use `git lfs pull --include="path/to/resource"` in that checkout when needed. Verify its byte count and `shasum -a 256` against the candidate Git pointer. Copy the resolved bytes. Never replace an icon or font with pointer text. Review license and notice changes at the same time.

## Advance the baseline

Update the pin only when the import represents that revision. A single backport stays a local adaptation with the original pin. For a revision update, preserve the old pin until the reviewed file changes are ready, then run

```sh
printf '%s\n' "$next" > docs/upstream-commit.txt
python3 scripts/upstream.py "$upstream" --record --ref "$next" --write-lists
python3 scripts/upstream.py "$upstream" --ref "$next" --check
git diff --stat
```

`--record` reads original blobs in a batch from the pinned Git tree, independent of the sibling's working files. It inventories Code, Gems, Registry if present, the root license files and cmake/AzAutoGen.py. Extend the mapping in [upstream.py](../scripts/upstream.py) if an import starts living elsewhere. Keep new standalone code outside imported namespaces. Review every path still listed as modified. A stale local version will appear as a modification too. For changes with the same baseline, use only `python3 scripts/upstream.py --write-lists` followed by `--check`.

## Verify

1. Rebuild with `cmake --preset release -DLUAIDE_LINK_MAPS=ON` and `cmake --build --preset release`. If a third-party pin changes, check its URL, SHA-256, license, ABI and the packaging script.
2. Run `python3 scripts/dependency_report.py build --report docs/dependency-files.tsv` and review the changes to compiler consumers, link maps and Qt inputs. Keep [the analysis](dependency-analysis.md) in sync.
3. Run the [test matrix](testing.md) with native Cocoa, including the package target. Check real breakpoints, stepping and variables after any change to the AZ frameworks, Lua, Qt or packet generation.
4. Refresh the metrics and provenance documentation. Rerun `--write-lists` and `--check`, inspect `git diff --check` and commit the reviewed update. Use `scripts/verify_standalone.py` on the new commit to validate the complete clean export.
