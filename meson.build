project('portico', 'c',
  version : '0.0.10',
  license : 'MIT',
  meson_version : '>=1.8.0',
  default_options : ['c_std=c23', 'warning_level=3', 'default_library=both', 'b_ndebug=if-release'],
)

# Only the optional graphics stack consumes Optics SDK packages.
cc = meson.get_compiler('c')
pkg = import('pkgconfig')
m_dep = cc.find_library('m', required : false)
portico_version_parts = meson.project_version().split('.')
# Graphics packages pin the Optics ABI independently of the Portico version.
optics_pkg_version = '=0.0.145'
portico_pkg_version = '=' + meson.project_version()
threads_dep = dependency('threads')
fs = import('fs')
portico_android = host_machine.system() == 'android'
if portico_android
  # Keep the NDK location out of installed pkg-config metadata, including
  # when prefer_static resolves system libraries to absolute .so paths.
  android_dep = declare_dependency(link_args : '-landroid')
  log_dep = declare_dependency(link_args : '-llog')
endif
component = get_option('component')
if component == 'sdk'
  gfx_dep = dependency('optics-gfx', version : optics_pkg_version, required : get_option('render'))
  opt_render = gfx_dep.found()
  opt_ui = opt_render and get_option('ui')
  if opt_ui
    text_dep = dependency('optics-text', version : optics_pkg_version, required : get_option('render'))
    opt_ui = text_dep.found()
  endif
  native_services = host_machine.system() in ['linux', 'windows', 'android']
  opt_gamepad = get_option('gamepad').require(native_services).allowed()
  opt_audio = get_option('audio').require(native_services).allowed()
  if opt_audio and host_machine.system() == 'linux'
    opt_audio = dependency('libpipewire-0.3', version : '>=0.3.50', required : get_option('audio')).found()
  endif
else
  if get_option('tests') or get_option('examples') or get_option('fuzz')
    error('Build the SDK to enable tests, examples or fuzzing')
  endif
  opt_render = false
endif
gfx_vulkan = opt_render and host_machine.system() in ['linux', 'android']
if gfx_vulkan and (get_option('examples') or get_option('tests'))
  vulkan_dep = portico_android ? declare_dependency(link_args : '-lvulkan') : dependency('vulkan')
endif
if host_machine.system() == 'linux'
  add_project_arguments('-D_GNU_SOURCE', language : 'c')
elif host_machine.system() == 'darwin'
  add_languages('objc', native : false, required : true)
  foreach lang : ['c', 'objc']
    add_project_arguments('-mmacosx-version-min=26.0', language : lang)
    add_project_link_arguments('-mmacosx-version-min=26.0', language : lang)
  endforeach
  add_project_arguments('-Werror=unguarded-availability-new', language : 'objc')
endif
add_project_arguments(
  cc.get_supported_arguments('-Wno-unused-parameter', '-Wno-missing-field-initializers'),
  language : 'c',
)
subdir('libs')

if gfx_vulkan and not portico_android and (get_option('examples') or get_option('tests'))
  subdir('examples/getting_started/shaders')
endif
if get_option('examples') and opt_render
  if portico_android
    subdir('examples/android')
  else
    subdir('examples/getting_started')
    subdir('examples/showcase')
    subdir('tools/probes')
  endif
endif

# Default test setup contract (FIRST + Silent):
# `meson test -C build` runs only the fast, headless correctness layers and
# tree gates (unit, integration, e2e, lint, tooling). Slow benchmarks, fuzz
# harnesses, and real-window compositor conformance tests are excluded by
# default and run only when explicitly requested via `--suite <name>`.
# When any sanitizer is enabled, the same exclusions are combined with the
# sanitizer environment (LSan suppressions, abort-on-error, 4x timeout).
default_excluded_suites = ['bench', 'fuzz', 'conformance']

san_opts = get_option('b_sanitize')
if san_opts != 'none' and san_opts != ''
  san_env = environment()

  if 'address' in san_opts or 'leak' in san_opts
    san_env.append('LSAN_OPTIONS', 'suppressions=' + meson.project_source_root() / 'tools' / 'config' / 'lsan.supp', 'exitcode=23', separator : ':')
  endif

  if 'address' in san_opts
    san_env.append('ASAN_OPTIONS', 'abort_on_error=1:halt_on_error=1', separator : ':')
    if host_machine.system() == 'linux'
      san_env.append('ASAN_OPTIONS', 'detect_leaks=1', separator : ':')
    endif
  endif

  if 'undefined' in san_opts
    san_env.append('UBSAN_OPTIONS', 'print_stacktrace=1:halt_on_error=1', separator : ':')
  endif

  if 'thread' in san_opts
    san_env.prepend('TSAN_OPTIONS', 'abort_on_error=1:halt_on_error=1', separator : ':')
  endif

  if 'memory' in san_opts
    san_env.prepend('MSAN_OPTIONS', 'abort_on_error=1:halt_on_error=1', separator : ':')
  endif

  add_test_setup(
    'sanitizer',
    env : san_env,
    exclude_suites : default_excluded_suites,
    timeout_multiplier : 4,
    is_default : true,
  )
else
  add_test_setup(
    'default',
    exclude_suites : default_excluded_suites,
    is_default : true,
  )
endif

if get_option('tests')
  py = import('python').find_installation('python3')
  lifecycle_tests = []
  lifecycle_unbuilt = []
  fuzz_corpora = {}
  version_args = [
    '-DPORTICO_PROJECT_VERSION_MAJOR=' + portico_version_parts[0],
    '-DPORTICO_PROJECT_VERSION_MINOR=' + portico_version_parts[1],
    '-DPORTICO_PROJECT_VERSION_PATCH=' + portico_version_parts[2],
  ]
  subdir('tests/support')
  if portico_android
    subdir('tests/android')
  else
    foreach mod : portico_libraries
      subdir('libs' / mod / 'tests')
    endforeach
    subdir('tests')
  endif
endif
