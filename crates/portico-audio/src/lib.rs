//! Native PCM playback independent of any window, event loop or renderer.
//!
//! ```no_run
//! use portico_audio::{Error, OutputStream};
//! fn pump(stream: &mut OutputStream, samples: &[f32]) -> Result<usize, Error> {
//!     // Preserve the unwritten portion for the next update.
//!     let frames = stream.write(samples)?;
//!     Ok(frames as usize * 2)
//! }
//! let mut stream = OutputStream::open(48_000, 2, 4096)?;
//! let interleaved_stereo = [0.0_f32; 1024];
//! let accepted = pump(&mut stream, &interleaved_stereo)?;
//! # Ok::<(), Error>(())
//! ```

pub use portico_audio_sys as sys;

use std::{fmt, ptr::NonNull};

/// An error returned by the PCM stream or its device.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Error {
    InvalidArgument,
    OutOfMemory,
    Unavailable,
    Disconnected,
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(match self {
            Self::InvalidArgument => "invalid PCM configuration or incomplete frame",
            Self::OutOfMemory => "cannot allocate the audio queue",
            Self::Unavailable => "audio output unavailable",
            Self::Disconnected => "audio output disconnected",
        })
    }
}

impl std::error::Error for Error {}

fn check(status: sys::portico_audio_result) -> Result<(), Error> {
    use sys::portico_audio_result::*;
    match status {
        PORTICO_AUDIO_OK => Ok(()),
        PORTICO_AUDIO_INVALID_ARGUMENT => Err(Error::InvalidArgument),
        PORTICO_AUDIO_OUT_OF_MEMORY => Err(Error::OutOfMemory),
        PORTICO_AUDIO_UNAVAILABLE => Err(Error::Unavailable),
        PORTICO_AUDIO_DISCONNECTED => Err(Error::Disconnected),
    }
}

/// A single producer feeding the default device. Dropping the stream stops
/// playback and discards queued samples. Reopen after [Error::Disconnected].
pub struct OutputStream {
    raw: NonNull<sys::portico_audio_output>,
    channels: usize,
}

impl OutputStream {
    /// Start playback, initially silent. Negotiating a device can block.
    /// Rates are 8000–192000 Hz, channels 1 or 2, capacity 1–1048576 frames.
    pub fn open(sample_rate: u32, channels: u32, capacity_frames: u32) -> Result<Self, Error> {
        let desc = sys::portico_audio_output_desc {
            sample_rate,
            channels,
            capacity_frames,
        };
        let mut raw = std::ptr::null_mut();
        // SAFETY: the descriptor is copied and raw is writable for the call.
        check(unsafe { sys::portico_audio_output_open(&desc, &mut raw) })?;
        Ok(Self {
            raw: NonNull::new(raw).ok_or(Error::Unavailable)?,
            channels: channels as usize,
        })
    }

    /// Queue normalized mono or interleaved stereo samples without blocking.
    /// Returns accepted **frames**, including zero on a full queue. Never
    /// drops a partial stereo frame. An empty device queue plays silence.
    pub fn write(&mut self, samples: &[f32]) -> Result<u32, Error> {
        if samples.len() % self.channels != 0 {
            return Err(Error::InvalidArgument);
        }
        let frames =
            u32::try_from(samples.len() / self.channels).map_err(|_| Error::InvalidArgument)?;
        let mut written = 0;
        // SAFETY: the slice holds exactly frames * channels floats. The C
        // call copies the accepted samples synchronously and retains no borrow.
        check(unsafe {
            sys::portico_audio_output_write(
                self.raw.as_ptr(),
                samples.as_ptr(),
                frames,
                &mut written,
            )
        })?;
        Ok(written)
    }

    /// Application queue depth. Does not include the hardware's own buffer.
    pub fn queued_frames(&self) -> Result<u32, Error> {
        let mut queued = 0;
        // SAFETY: self owns this stream and queued is writable.
        check(unsafe { sys::portico_audio_output_queued(self.raw.as_ptr(), &mut queued) })?;
        Ok(queued)
    }

    /// Discard queued audio on the next callback, retaining subsequent writes.
    pub fn clear(&mut self) -> Result<(), Error> {
        // SAFETY: self exclusively owns this stream.
        check(unsafe { sys::portico_audio_output_clear(self.raw.as_ptr()) })
    }

    /// Pause or resume playback without closing the output stream.
    /// While paused the device callback emits silence without advancing the ring queue.
    pub fn set_paused(&mut self, paused: bool) -> Result<(), Error> {
        // SAFETY: self exclusively owns this stream.
        check(unsafe { sys::portico_audio_output_set_paused(self.raw.as_ptr(), paused) })
    }

    /// Query whether playback is currently paused.
    pub fn is_paused(&self) -> Result<bool, Error> {
        let mut paused = false;
        // SAFETY: self owns this stream and paused is writable.
        check(unsafe { sys::portico_audio_output_is_paused(self.raw.as_ptr(), &mut paused) })?;
        Ok(paused)
    }
}

impl Drop for OutputStream {
    fn drop(&mut self) {
        // SAFETY: this is the only owning handle. Close joins audio callbacks.
        unsafe { sys::portico_audio_output_close(self.raw.as_ptr()) }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn rejects_invalid_formats_before_device_selection() {
        for (rate, channels, capacity) in [
            (0, 1, 1024),
            (48000, 0, 1024),
            (48000, 3, 1024),
            (48000, 2, 0),
            (48000, 2, u32::MAX),
        ] {
            assert!(matches!(
                OutputStream::open(rate, channels, capacity),
                Err(Error::InvalidArgument)
            ));
        }
    }

    #[test]
    #[cfg_attr(
        not(target_os = "android"),
        ignore = "requires a configured default audio sink"
    )]
    fn device_consumes_complete_frames() {
        use std::time::{Duration, Instant};
        let mut stream = OutputStream::open(48_000, 2, 1000).unwrap();
        assert_eq!(stream.write(&[0.0]), Err(Error::InvalidArgument));
        assert_eq!(stream.write(&[0.0; 2048]), Ok(1000));
        let start = Instant::now();
        while stream.queued_frames().unwrap() > 0 {
            assert!(start.elapsed() < Duration::from_secs(2));
            std::thread::sleep(Duration::from_millis(5));
        }
        stream.clear().unwrap();
    }
}
