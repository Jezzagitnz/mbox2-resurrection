# Third-Party Notices

This file records third-party software and architectural references used by the Mbox 2 resurrection project. It does not relicense third-party works.

## Matt Housley — Eleven Rack Driver

- Project: [eleven-rack-driver](https://github.com/Matt-Housley/eleven-rack-driver)
- Author: Matt Housley
- Licence: MIT
- Upstream licence: [LICENSE](https://github.com/Matt-Housley/eleven-rack-driver/blob/main/LICENSE)
- Preserved licence text in this repository: [LICENSES/MIT-Matt-Housley.txt](../LICENSES/MIT-Matt-Housley.txt)
- Reference areas: user-space USB engine architecture, asynchronous isochronous transfer management, shared-memory audio ring, Core Audio AudioServerPlugIn structure, engine supervision and playback timing analysis.
- Mbox status: architecture and selected implementation patterns are being evaluated for adaptation. No claim is made that the Eleven Rack hardware protocol or driver is compatible with Mbox 2.
- Source-code status: no Matt-authored source code has yet been copied into the Mbox 2 project. If source code is later copied or substantially adapted with permission under the MIT licence, the upstream copyright and permission notice must accompany all copies or substantial portions, and adapted files must be identified with their modifications.
- Scope: the MIT licence applies to Matt Housley's original material only. It does not apply to independently written Mbox 2 code, the project as a whole, or architectural ideas considered independently of protected expression.

## Project licences

The Mbox project README identifies project-created software/driver code as GPL-3.0-only and original project documentation as CC BY 4.0. Third-party code and materials remain under their respective licences. This notice does not change those terms.

The root `LICENSE` file remains the unmodified GNU GPL version 3 text for the project components designated GPL-3.0-only. Matt Housley's MIT licence is kept as a separate third-party licence; it is not appended to or substituted for the GPL text.

Before importing source code, preserve the upstream licence and copyright notices and record the exact upstream revision and files used. Keep third-party code clearly distinguishable from Mbox-specific implementation and research.
