# Resolve application directories

Resolve storage before the first frame with `portico-platform`. Pass the
resulting `AppDirs` into your storage code so it can run on any host.

```rust
use portico_platform::AppDirs;
use std::{io, path::PathBuf};

fn history_path(dirs: &AppDirs) -> io::Result<PathBuf> {
    dirs.create_all()?;
    Ok(dirs.data().join("focus.sqlite3"))
}
```

- On desktop, call `AppDirs::discover("montime")?` with a stable directory
  name unique to the application. On Linux each absolute XDG home overrides
  its own HOME fallback. On Windows configuration goes under `APPDATA`,
  data under `LOCALAPPDATA` and cache inside the local data directory.
- On Android, use the `AppDirs` supplied by the
  [NativeActivity entry point](run-on-android.md#start-a-rust-application).
  The activity supplies its private files directory for both configuration
  and data, and `getCacheDir()` for disposable files. Use distinct filenames
  for preferences and history. Resolve the paths again at startup and persist
  only relative names within the application.
- For a sandbox or test, inject `AppDirs::from_paths(config, data, cache)?`.
  Provide absolute paths free of NUL and `..` components. Keep persistent
  directories outside the cache tree so clearing the cache leaves them intact.
  The checks compare path components. Hosts must also account for aliases
  such as symbolic links.

`discover()` and `from_paths()` perform no filesystem operations.
`create_all()` creates missing directories and parents, requests mode
`0700` for new Unix directories and preserves existing permissions.
On failure, earlier creations remain in place. Applications that use only
one directory can create that directory separately.

Store small transient interface state through the activity callback. The
application controls data formats, migration and backup policy. Write durable
settings and history independently of frame rendering or surface loss.
A countdown that must survive process death needs its own persisted state,
recovery rules and native scheduling policy.
