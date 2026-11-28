# Documentation sources

The public manual is built with **CyDoc 0.2.0**, from its official built checkout or
package. CyDoc is not required to read the exported manual or to build CyPhonyr.
Node.js 22+ is required for generation. Obtain CyDoc from
[its source repository](https://github.com/MrMybal/CyDoc), build that checkout following
its instructions, and verify that its `package.json` version is exactly `0.2.0`.

From the CyPhonyr repository root, pass the location of that built checkout or extracted
package to the version-checked build command:

```sh
node .CyDocBuild/build.mjs /path/to/CyDoc
```

The command runs CyDoc's `check`, which validates and writes the complete
`Documentation/` export. Keep both language trees current: `revision` in English and
`sourceRevision` in French must match. Page IDs and explicit anchor IDs are shared
between locales. Keep generation notes and local diagnostics outside `manual/`.

Distribute `Documentation.html`, `DocAI.md` and all of `DocData/` together. CMake installs
the complete export under `share/CyPhonyr/Documentation/`. Open the HTML directly in a
browser; reading requires no server, Node.js, account or connection.
