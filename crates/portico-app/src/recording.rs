//! Callback-scoped drawing for the host-owned encoder.
use crate::{gfx, sys};
use std::marker::PhantomData;

/// The display scale and recording commands for one host canvas callback.
pub struct RecordHost<'a> {
    commands: RecordCommands<'a>,
    scale: f32,
}

impl<'a> RecordHost<'a> {
    pub(crate) unsafe fn from_raw(encoder: *mut sys::optics_gfx_encoder, scale: f32) -> Self {
        // SAFETY: the render adapter lends this encoder exclusively for 'a.
        Self {
            commands: RecordCommands {
                encoder: unsafe { gfx::Encoder::borrow_raw(encoder) },
                _scope: PhantomData,
            },
            scale,
        }
    }

    /// Borrow the current recorder. The host finishes it after the callback.
    ///
    /// ```compile_fail
    /// use portico_app::RecordHost;
    /// fn finish(mut host: RecordHost<'_>) {
    ///     let _ = host.encoder().finish();
    /// }
    /// ```
    ///
    /// ```compile_fail
    /// use portico_app::{RecordHost, gfx::Encoder};
    /// fn take(mut host: RecordHost<'_>) -> Encoder {
    ///     std::mem::replace(host.encoder(), Encoder::new().unwrap())
    /// }
    /// ```
    pub fn encoder(&mut self) -> &mut RecordCommands<'a> {
        &mut self.commands
    }

    /// Current display scale factor.
    pub fn scale(&self) -> f32 {
        self.scale
    }
}

/// Drawing operations of [`gfx::Encoder`] scoped to the recording callback.
/// For helpers requiring an owned encoder, record a child list separately
/// and insert it with [`Self::draw_display_list`].
pub struct RecordCommands<'a> {
    encoder: gfx::Encoder,
    _scope: PhantomData<&'a mut gfx::Encoder>,
}

// Expose the drawing methods only. DerefMut would let mem::replace move
// the borrowed encoder into an owning variable outside the callback.
macro_rules! commands {
    ($($name:ident($($param:ident: $ty:ty),*) $(-> $result:ty)?;)+) => {
        $(
            #[doc = concat!("See [`gfx::Encoder::", stringify!($name), "`].")]
            #[allow(clippy::too_many_arguments)]
            pub fn $name(&mut self, $($param: $ty),*) $(-> $result)? {
                self.encoder.$name($($param),*)
            }
        )+
    };
}

impl RecordCommands<'_> {
    /// Borrow the raw encoder for unsafe integration during this callback.
    pub fn as_raw(&self) -> *mut sys::optics_gfx_encoder {
        self.encoder.as_raw()
    }

    commands! {
        draw_display_list(list: &gfx::DisplayList) -> Result<(), gfx::Error>;
        fill_rect(x: f32, y: f32, w: f32, h: f32, color: u32);
        stroke_rect(x: f32, y: f32, w: f32, h: f32, color: u32, width: f32);
        fill_rrect(x: f32, y: f32, w: f32, h: f32, radii: impl Into<gfx::CornerRadii>,
                   curvature: f32, color: u32);
        draw_rrect_shadow(x: f32, y: f32, w: f32, h: f32, radii: impl Into<gfx::CornerRadii>,
                          curvature: f32, offset_x: f32, offset_y: f32, blur: f32, spread: f32,
                          color: u32);
        stroke_rrect(x: f32, y: f32, w: f32, h: f32, radii: impl Into<gfx::CornerRadii>,
                     curvature: f32, color: u32, width: f32);
        fill_path(path: &gfx::Path<'_>, rule: gfx::FillRule, brush: &gfx::Brush);
        stroke_path(path: &gfx::Path<'_>, stroke: gfx::StrokeStyle, brush: &gfx::Brush);
        draw_image_slot(x: f32, y: f32, w: f32, h: f32, slot: u32, style: gfx::ImageStyle);
        save();
        restore();
        clip_rect(rect: (f32, f32, f32, f32));
        save_layer(bounds: Option<(f32, f32, f32, f32)>, opacity: f32);
        save_layer_rrect(bounds: (f32, f32, f32, f32), opacity: f32,
                         corner_radii: impl Into<gfx::CornerRadii>, corner_curvature: f32);
        translate(x: f32, y: f32);
        scale(sx: f32, sy: f32);
        rotate(radians: f32);
    }
}
