//! Shared entry point for graphics -sys build scripts. The platform helper
//! owns component selection, while optics-build keeps the full graphics
//! closure on one linkage and configures bindgen for the selected SDK.

use optics_build::{ProbedLib, SysLibConfig};
use portico_build::Package;

pub fn probe_and_link(cfg: &SysLibConfig<'_>) -> ProbedLib {
    let component = cfg.pkg_name.strip_prefix("portico-").unwrap();
    let selection = portico_build::package(component, cfg.dep_env_prefixes);
    // SAFETY: these standalone build scripts are single-threaded and set
    // the package override before running bindgen or loading libclang.
    unsafe {
        match selection {
            Package::Meson(dir) => std::env::set_var(format!("{}_BUILD_DIR", cfg.env_prefix), dir),
            Package::Installed => {
                std::env::set_var(format!("{}_USE_INSTALLED", cfg.env_prefix), "1")
            }
            Package::Prebuilt(_) => {} // optics-build reads PORTICO_PREBUILT_DIR directly.
        }
    }
    optics_build::probe_and_link(cfg)
}
