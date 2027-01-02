use super::{fill_box, finite_pos};
use crate::{Color, Frame, Response, Style, cstr, sys};

/// Aspect-ratio fitting policy for [`ImageBuilder`] (`portico_ui_image_fit`).
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum ImageFit {
    /// Stretch the texture to fill the widget's box (default).
    #[default]
    Fill,
    /// Preserve the texture's aspect ratio inside the box, centered.
    Contain,
    /// Preserve the texture's aspect ratio to fill the box, center-cropped.
    Cover,
}

impl ImageFit {
    pub(crate) fn raw(self) -> sys::portico_ui_image_fit {
        match self {
            ImageFit::Fill => sys::portico_ui_image_fit::PORTICO_UI_IMAGE_FILL,
            ImageFit::Contain => sys::portico_ui_image_fit::PORTICO_UI_IMAGE_CONTAIN,
            ImageFit::Cover => sys::portico_ui_image_fit::PORTICO_UI_IMAGE_COVER,
        }
    }
}

/// Fluent safe builder for `portico_ui_image`.
///
/// The C widget retains its own reference to the underlying `optics_gfx_image`
/// for the lifetime of the frame's commands, so `image` only needs to live for
/// the [`ImageBuilder::show`] call. Leaving width and height unset uses the
/// image's intrinsic dimensions; setting only one axis preserves aspect ratio.
pub struct ImageBuilder<'a, 'frame> {
    frame: &'a mut Frame<'frame>,
    image: &'a optics_gfx::Image,
    revision: u64,
    id: Option<&'a str>,
    tooltip: Option<&'a str>,
    style: Option<Style>,
    box_: sys::portico_ui_box,
    width: f32,
    height: f32,
    tint: Color,
    fit: ImageFit,
}

impl<'a, 'frame> ImageBuilder<'a, 'frame> {
    pub(crate) fn new(frame: &'a mut Frame<'frame>, image: &'a optics_gfx::Image) -> Self {
        Self {
            frame,
            image,
            revision: 0,
            id: None,
            tooltip: None,
            style: None,
            box_: sys::portico_ui_box::default(),
            width: 0.0,
            height: 0.0,
            tint: Color::TRANSPARENT,
            fit: ImageFit::Fill,
        }
    }

    /// Monotonic content revision for damage/cache hashing (`0` = 64-bit
    /// image pointer identity, ADR-0008). Equal non-zero revisions promise
    /// identical pixels; bumping the revision invalidates caches even when
    /// allocator address reuse yields the same image pointer.
    #[inline]
    pub fn revision(mut self, revision: u64) -> Self {
        self.revision = revision;
        self
    }

    #[inline]
    pub fn id(mut self, id: &'a str) -> Self {
        self.id = Some(id);
        self
    }

    #[inline]
    pub fn tooltip(mut self, tip: &'a str) -> Self {
        self.tooltip = Some(tip);
        self
    }

    #[inline]
    pub fn size(mut self, w: f32, h: f32) -> Self {
        self.width = finite_pos(w);
        self.height = finite_pos(h);
        self
    }

    #[inline]
    pub fn width(mut self, w: f32) -> Self {
        self.width = finite_pos(w);
        self
    }

    #[inline]
    pub fn height(mut self, h: f32) -> Self {
        self.height = finite_pos(h);
        self
    }

    #[inline]
    pub fn min_width(mut self, w: f32) -> Self {
        self.box_.min_width = finite_pos(w);
        self
    }

    #[inline]
    pub fn max_width(mut self, w: f32) -> Self {
        self.box_.max_width = finite_pos(w);
        self
    }

    #[inline]
    pub fn min_height(mut self, h: f32) -> Self {
        self.box_.min_height = finite_pos(h);
        self
    }

    #[inline]
    pub fn max_height(mut self, h: f32) -> Self {
        self.box_.max_height = finite_pos(h);
        self
    }

    #[inline]
    pub fn flex(mut self, grow: f32) -> Self {
        self.box_.flex = finite_pos(grow);
        self
    }

    #[inline]
    pub fn fit(mut self, fit: ImageFit) -> Self {
        self.fit = fit;
        self
    }

    #[inline]
    pub fn tint(mut self, tint: Color) -> Self {
        self.tint = tint;
        self
    }

    #[inline]
    pub fn corner_radius(mut self, radius: f32) -> Self {
        let st = self
            .style
            .unwrap_or_default()
            .with_corner_radius(finite_pos(radius));
        self.style = Some(st);
        self
    }

    #[inline]
    pub fn style(mut self, style: Style) -> Self {
        self.style = Some(self.style.map_or(style, |base| base.merge(style)));
        self
    }

    pub fn show(mut self) -> Response {
        let c_id = self.id.map(cstr);
        let c_tip = self.tooltip.map(cstr);
        fill_box(&mut self.box_, &c_id, &c_tip, self.style);
        let opts = sys::portico_ui_image_opts {
            box_: self.box_,
            image: self.image.as_raw(),
            revision: self.revision,
            width: self.width,
            height: self.height,
            tint: self.tint.raw(),
            fit: self.fit.raw(),
        };
        Response::from_raw(unsafe { sys::portico_ui_image(self.frame.as_raw(), &opts) })
    }
}
