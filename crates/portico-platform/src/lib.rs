//! Resolve application storage without starting a window or loading a renderer.
//!
//! Choose stable basenames inside these directories. The application decides
//! when to create them, what to store and how to migrate it.

#![forbid(unsafe_code)]

use std::io;
use std::path::{Path, PathBuf};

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
    /// No component is appended and no filesystem access takes place.
    pub fn from_paths(config: PathBuf, data: PathBuf, cache: PathBuf) -> io::Result<Self> {
        if !config.is_absolute() || !data.is_absolute() || !cache.is_absolute() {
            return Err(io::Error::new(
                io::ErrorKind::InvalidInput,
                "application directories must be absolute",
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
    fn host_may_share_private_files_but_must_provide_absolute_paths() {
        let base = std::env::temp_dir();
        let files = base.join("files");
        let cache = base.join("cache");
        let dirs = AppDirs::from_paths(files.clone(), files.clone(), cache.clone()).unwrap();
        assert_eq!(dirs.config(), files);
        assert_eq!(dirs.data(), files);
        assert_eq!(dirs.cache(), cache);
        for index in 0..3 {
            let mut paths = [files.clone(), files.clone(), cache.clone()];
            paths[index] = "relative".into();
            let [config, data, cache] = paths;
            assert_eq!(
                AppDirs::from_paths(config, data, cache).unwrap_err().kind(),
                io::ErrorKind::InvalidInput
            );
        }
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
        let dirs = desktop("koi", |key| (key != "HOME").then(|| "/private".into())).unwrap();
        assert_eq!(dirs.config(), Path::new("/private/koi"));
        assert_eq!(dirs.cache(), Path::new("/private/koi"));
        assert_eq!(
            desktop("koi", |_| None).unwrap_err().kind(),
            io::ErrorKind::NotFound
        );
        assert!(desktop("koi", |_| Some("relative".into())).is_err());
    }
}
