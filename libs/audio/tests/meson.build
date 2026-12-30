# Test the production queue with a deterministic device callback and no
# access to the user's audio server.
audio_queue_test = executable('test_audio_queue',
  ['test_audio_queue.c', '../src/audio.c'],
  include_directories : audio_inc,
  dependencies : [optics_test_dep, threads_dep],
  c_args : ['-DPORTICO_AUDIO_STATIC=1'],
)
test('audio_queue', audio_queue_test, suite : 'unit')
lifecycle_tests += audio_queue_test

audio_api_test = executable('test_audio_api', 'test_audio_api.c',
  dependencies : [optics_test_dep, audio_dep],
  c_args : get_option('default_library') == 'static' ? ['-DPORTICO_AUDIO_STATIC=1'] : [],
)
test('audio_api', audio_api_test, suite : 'integration')

# WirePlumber 0.5 profiles allow parallel sessions with all hardware disabled.
if host_machine.system() == 'linux' and not meson.is_cross_build()
  test('audio_pipewire_fixture', py,
    args : ['-B', files('test_pipewire_fixture.py')],
    suite : 'unit', timeout : 10,
  )
  private_dbus = find_program('dbus-run-session', required : false)
  wireplumber = find_program('wireplumber', required : false)
  have_daemons = private_dbus.found() and wireplumber.found()
  foreach tool : ['wpctl', 'pipewire', 'timeout']
    have_daemons = have_daemons and find_program(tool, required : false).found()
  endforeach
  if have_daemons
    wp_version = run_command(wireplumber, '--version', check : true).stdout().strip().split()[-1]
    if wp_version.version_compare('>=0.5')
      audio_stream_test = executable('test_audio_pipewire', 'test_audio_pipewire.c',
        dependencies : [optics_test_dep, audio_dep],
      )
      test('audio_pipewire', private_dbus,
        args : ['--', py.full_path(), files('pipewire.py'), audio_stream_test],
        suite : 'integration', timeout : 25,
      )
      if find_program('pw-cli', required : false).found() and find_program('pw-dump', required : false).found()
        test('audio_sink_removal', private_dbus,
          args : ['--', py.full_path(), files('pipewire.py'), audio_stream_test, '--unplug'],
          suite : 'integration', timeout : 25,
        )
      endif
    endif
  endif
endif

if host_machine.system() == 'windows'
  wasapi_stream_test = executable('test_wasapi_stream',
    ['test_wasapi_stream.c', '../src/audio.c', '../src/wasapi.c'],
    include_directories : audio_inc, dependencies : [optics_test_dep] + audio_deps,
    c_args : ['-DPORTICO_AUDIO_STATIC=1'],
  )
  test('audio_wasapi_stream', wasapi_stream_test, suite : 'unit', timeout : 25)

  wasapi_test = executable('test_wasapi', 'test_wasapi.c',
    dependencies : [optics_test_dep, audio_dep, cc.find_library('ole32')],
    c_args : get_option('default_library') == 'static' ? ['-DPORTICO_AUDIO_STATIC=1'] : [],
  )
  test('audio_wasapi', wasapi_test, suite : 'integration', timeout : 25)
endif
