# Resolve application directories

Use `portico-platform` for directory discovery independently of graphics.
The host supplies absolute application-specific paths. The application creates
directories when needed and controls migration, backup policy and file formats.

```rust
use portico_platform::AppDirs;
use std::{fs, io, path::PathBuf};

fn history_path(dirs: &AppDirs) -> io::Result<PathBuf> {
    fs::create_dir_all(dirs.data())?;
    Ok(dirs.data().join("focus.sqlite3"))
}
```

On desktop use `AppDirs::discover("montime")?`. On Linux, explicit absolute
XDG paths take priority over the HOME defaults. For a sandbox or tests use
`AppDirs::from_paths(config, data, cache)`. On Android, receive the directories
from the [NativeActivity entry point](../../crates/portico-android/examples/portico_mobile.rs).
The configuration and data paths may coincide. Use distinct file names.
Treat cache entries as disposable.

Store small transient interface state through the activity callback. Write
durable settings and history independently of frame rendering or surface loss.
A countdown that must survive process death needs its own persisted state,
recovery rules and native scheduling policy.
