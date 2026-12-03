# common

Definitions and errors used everywhere (`defines.h`, `fferror.h`), and the registries:

- `registry/toolregistry.h`: tools with their parameters, run on a context; the source of the Tools tab, script
  functions and help of every tool
- `registry/datacatalog.h`: the data catalog: named maps, vectors and tables of a session
- `registry/docsdb.h`: the help pages (from `data/docs/*.json`, embedded with `tools/docs/embed_docs.mjs` in
  `docsdb_data.h`)
