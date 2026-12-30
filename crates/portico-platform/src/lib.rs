//! Resolve application storage without starting a window or loading a renderer.
//!
//! Choose stable basenames inside these directories. The application decides
//! when to create them, what to store and how to migrate it.

#![forbid(unsafe_code)]

use std::path::{Component, Path, PathBuf};
use std::{fs, io};

/// Absolute application-specific directories. Config and data can coincide.
/// Files under cache must always be safe to regenerate.
#[derive(Clone, Debug, Eq, PartialEq)]
pub struct AppDirs {
    config: PathBuf,
    data: PathBuf,
    cache: PathBuf,
}

impl AppDirs {
    /// Accept fully scoped paths provided by a sandbox, host or test fixture.
    /// Each must be absolute and free of NUL and parent components. Neither
    /// persistent path may equal or sit below the disposable cache directory.
    /// Checks are lexical. The host must account for symlinks and other aliases.
    /// No component is appended and no filesystem access takes place.
    pub fn from_paths(config: PathBuf, data: PathBuf, cache: PathBuf) -> io::Result<Self> {
        for path in [&config, &data, &cache] {
            if !path.is_absolute()
                || path.as_os_str().as_encoded_bytes().contains(&0)
                || path.components().any(|part| part == Component::ParentDir)
            {
                return Err(io::Error::new(
                    io::ErrorKind::InvalidInput,
                    "expected absolute application directories without NUL or parent components",
                ));
            }
        }
        if config.starts_with(&cache) || data.starts_with(&cache) {
            return Err(io::Error::new(
                io::ErrorKind::InvalidInput,
                "persistent directories must be outside the disposable cache",
            ));
        }
        Ok(Self {
            config,
            data,
            cache,
        })
    }

    /// Resolve a fixed application directory name against desktop user roots.
    ///
    /// Linux uses XDG config, data and cache homes, with independent HOME
    /// fallbacks. macOS uses Application Support and Caches under ~/Library.
    /// Windows uses APPDATA for config and LOCALAPPDATA for data and cache.
    /// Hosts that redirect storage can pass their paths to [Self::from_paths].
    #[cfg(any(target_os = "linux", target_os = "macos", windows))]
    pub fn discover(name: &str) -> io::Result<Self> {
        desktop(name, |key| std::env::var_os(key).map(PathBuf::from))
    }

    /// Create the configured directories and missing parents on demand.
    /// Existing directories keep their permissions. New Unix directories
    /// request mode 0700, subject to the process umask. Other platforms
    /// use the system defaults. On error, earlier creations remain in place.
    pub fn create_all(&self) -> io::Result<()> {
        let mut builder = fs::DirBuilder::new();
        builder.recursive(true);
        #[cfg(unix)]
        {
            use std::os::unix::fs::DirBuilderExt;
            builder.mode(0o700);
        }
        builder.create(&self.config)?;
        if self.data != self.config {
            builder.create(&self.data)?;
        }
        builder.create(&self.cache)
    }

    /// Persistent user preferences.
    #[must_use]
    pub fn config(&self) -> &Path {
        &self.config
    }

    /// Persistent user data, including databases.
    #[must_use]
    pub fn data(&self) -> &Path {
        &self.data
    }

    /// Disposable files.
    #[must_use]
    pub fn cache(&self) -> &Path {
        &self.cache
    }
}

#[cfg(any(target_os = "linux", target_os = "macos", windows))]
fn desktop(name: &str, env: impl Fn(&str) -> Option<PathBuf>) -> io::Result<AppDirs> {
    if name.is_empty() || name.contains(['/', '\\', '\0', ':']) || name.ends_with(['.', ' ']) {
        return Err(io::Error::new(
            io::ErrorKind::InvalidInput,
            "expected a single application directory name",
        ));
    }
    let absolute = |key: &str| env(key).filter(|p| p.is_absolute());
    let required = |key: &str| {
        absolute(key).ok_or_else(|| {
            io::Error::new(io::ErrorKind::NotFound, format!("missing absolute {key}"))
        })
    };

    #[cfg(target_os = "linux")]
    {
        let resolve = |key, fallback| -> io::Result<PathBuf> {
            let root = match absolute(key) {
                Some(root) => root,
                None => required("HOME")?.join(fallback),
            };
            Ok(root.join(name))
        };
        AppDirs::from_paths(
            resolve("XDG_CONFIG_HOME", ".config")?,
            resolve("XDG_DATA_HOME", ".local/share")?,
            resolve("XDG_CACHE_HOME", ".cache")?,
        )
    }
    #[cfg(target_os = "macos")]
    {
        let library = required("HOME")?.join("Library");
        let data = library.join("Application Support").join(name);
        AppDirs::from_paths(data.clone(), data, library.join("Caches").join(name))
    }
    #[cfg(windows)]
    {
        let config = required("APPDATA")?.join(name);
        let data = required("LOCALAPPDATA")?.join(name);
        let cache = data.join("Cache");
        AppDirs::from_paths(config, data, cache)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn host_may_share_private_files_but_must_provide_scoped_paths() {
        let base = std::env::temp_dir();
        let files = base.join("files");
        let cache = base.join("cache");
        let dirs = AppDirs::from_paths(files.clone(), files.clone(), cache.clone()).unwrap();
        assert_eq!(dirs.config(), files);
        assert_eq!(dirs.data(), files);
        assert_eq!(dirs.cache(), cache);
        for bad in [
            PathBuf::from("relative"),
            base.join("bad\0path"),
            base.join("app/../other"),
        ] {
            for index in 0..3 {
                let mut paths = [files.clone(), files.clone(), cache.clone()];
                paths[index] = bad.clone();
                let [config, data, cache] = paths;
                assert_eq!(
                    AppDirs::from_paths(config, data, cache).unwrap_err().kind(),
                    io::ErrorKind::InvalidInput
                );
            }
        }
    }

    #[test]
    fn disposable_storage_must_never_cover_a_persistent_root() {
        let base = std::env::temp_dir();
        let files = base.join("files");
        let cache = base.join("cache");
        for (config, data) in [
            (files.clone(), cache.clone()),
            (cache.join("settings"), files.clone()),
            (files.clone(), cache.join("history")),
        ] {
            assert_eq!(
                AppDirs::from_paths(config, data, cache.clone())
                    .unwrap_err()
                    .kind(),
                io::ErrorKind::InvalidInput
            );
        }
        // Windows conventionally places its cache inside the local data root.
        AppDirs::from_paths(files.clone(), files.clone(), files.join("Cache")).unwrap();
    }

    #[test]
    fn private_directories_are_created_explicitly_and_isolated_per_app() -> io::Result<()> {
        use std::time::SystemTime;

        let stamp = SystemTime::now()
            .duration_since(SystemTime::UNIX_EPOCH)
            .unwrap();
        let base = std::env::temp_dir().join(format!(
            "portico-dirs-{}-{}",
            std::process::id(),
            stamp.as_nanos()
        ));
        fs::create_dir(&base)?;
        let files = base.join("first/files");
        let first = AppDirs::from_paths(files.clone(), files, base.join("first/cache"))?;
        let second = AppDirs::from_paths(
            base.join("second/config"),
            base.join("second/data"),
            base.join("second/cache"),
        )?;
        assert!(!first.data().exists());
        first.create_all()?;
        assert!(first.cache().is_dir() && !second.data().exists());
        #[cfg(unix)]
        {
            use std::os::unix::fs::PermissionsExt;
            for path in [first.data(), first.cache()] {
                assert_eq!(fs::metadata(path)?.permissions().mode() & 0o077, 0);
            }
        }
        fs::write(first.data().join("history"), b"saved")?;
        fs::remove_dir(first.cache())?;
        first.create_all()?;
        assert!(first.cache().is_dir());
        assert_eq!(fs::read(first.data().join("history"))?, b"saved");

        second.create_all()?;
        assert!(second.config().is_dir() && second.data().is_dir());
        assert!(!second.data().join("history").exists());
        fs::remove_dir(second.cache())?;
        fs::write(second.cache(), b"conflict")?;
        assert!(second.create_all().is_err());
        assert_eq!(fs::read(second.cache())?, b"conflict");
        fs::remove_dir_all(base)
    }

    #[test]
    #[cfg(any(target_os = "linux", target_os = "macos", windows))]
    fn desktop_rejects_path_like_names_before_environment_lookup() {
        for name in ["", ".", "..", "/a", "a/b", "a\\b", "C:dir", "a\0b", ".. "] {
            assert_eq!(
                desktop(name, |_| panic!("unexpected lookup"))
                    .unwrap_err()
                    .kind(),
                io::ErrorKind::InvalidInput
            );
        }
    }

    #[test]
    #[cfg(target_os = "linux")]
    fn xdg_falls_back_independently_for_relative_and_empty_paths() {
        let dirs = desktop("montime", |key| {
            Some(PathBuf::from(match key {
                "HOME" => "/home/user",
                "XDG_CONFIG_HOME" => "",
                "XDG_DATA_HOME" => "/mnt/data",
                "XDG_CACHE_HOME" => "relative",
                _ => unreachable!(),
            }))
        })
        .unwrap();
        assert_eq!(dirs.config(), Path::new("/home/user/.config/montime"));
        assert_eq!(dirs.data(), Path::new("/mnt/data/montime"));
        assert_eq!(dirs.cache(), Path::new("/home/user/.cache/montime"));
        let defaults = desktop("montime", |key| {
            (key == "HOME").then(|| "/home/user".into())
        })
        .unwrap();
        assert_eq!(
            defaults.data(),
            Path::new("/home/user/.local/share/montime")
        );
    }

    #[test]
    #[cfg(target_os = "linux")]
    fn home_is_required_only_for_fallback_and_must_be_absolute() {
        let dirs = desktop("koi", |key| match key {
            "HOME" => None,
            "XDG_CACHE_HOME" => Some("/cache".into()),
            _ => Some("/private".into()),
        })
        .unwrap();
        assert_eq!(dirs.config(), Path::new("/private/koi"));
        assert_eq!(dirs.cache(), Path::new("/cache/koi"));
        assert_eq!(
            desktop("koi", |_| None).unwrap_err().kind(),
            io::ErrorKind::NotFound
        );
        assert!(desktop("koi", |_| Some("relative".into())).is_err());
    }
}
