# Documentation components

The manual is generated from a built official CyDoc 0.2.0 checkout. Generation uses
Node.js 22+; it is not required by readers or by the CyPhonyr engine.

| Component | Version used | License | Scope |
| --- | --- | --- | --- |
| [CyDoc](https://github.com/MrMybal/CyDoc) | 0.2.0 | [MIT](licenses/CyDoc.txt) | Offline reader and generation tools |
| [marked](https://github.com/markedjs/marked) | 17.0.6 | [MIT](licenses/marked.txt) | Build-time Markdown |
| [PrismJS](https://github.com/PrismJS/prism) | 1.30.0 | [MIT](licenses/PrismJS.txt) | Build-time syntax highlighting |
| [esbuild](https://github.com/evanw/esbuild) | 0.25.12 | [MIT](licenses/esbuild.txt) | Reader bundling at build time |

The complete license texts are also included in the manual's
`DocData/assets/notices/` directory. No optional CyDoc media module or Three.js is used.
Engine dependency notices remain part of the CyDSP and CyAudioCore packages; consult
those packages' manifests and complete notices for enabled components.
