# Negative JSON fixtures

These documents are intentionally invalid and support manual/debugging reproduction of stable parser errors. The automated suite also constructs the complete `TEST_PLAN.md` negative matrix in memory so that each mutation starts from the canonical sample.

- `malformed.json`: truncated JSON (`WRITEROS_ERROR_PARSE`)
- `wrong-version.json`: unsupported format version (`WRITEROS_ERROR_UNSUPPORTED_VERSION`)
- `unsafe-page-path.json`: page content escapes the project (`WRITEROS_ERROR_UNSAFE_PATH`)
