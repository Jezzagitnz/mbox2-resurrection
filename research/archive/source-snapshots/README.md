# Archived pre-change source snapshots

These files were previously stored beside live application source with `.before-*` names. They have been moved here to keep the active source tree clear while retaining every snapshot verbatim.

- Original paths are preserved beneath `Mbox2Control/`.
- These files are historical reference material, not build inputs.
- No source snapshot was discarded; Git history also retains the original paths and revisions.
- A repository-wide code search found no references to the snapshot filenames. The Xcode project uses the live `Mbox2Control` folder as its target source tree; moving extensionless backup files out of that folder prevents them being mistaken for active app content.
- Do not restore a snapshot over live source without reviewing its diff against the current implementation.

Archived during the 21 December 2026 repository cleanup.
