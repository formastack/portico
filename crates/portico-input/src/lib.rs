//! Pointer conversions for hosts with separate window and framebuffer units.
//! Absolute events follow the visible viewport. Captured motion has no
//! window position, pixel density or frame duration associated with it.
#![no_std]
#![forbid(unsafe_code)]

/// A fitted viewport in continuous coordinates. Edges are half-open.
#[derive(Debug, Clone, Copy, Default, PartialEq)]
pub struct Viewport {
    pub origin: [f32; 2],
    pub size: [f32; 2],
}

impl Viewport {
    /// Compute a centered, aspect-preserving content rectangle in pixels.
    /// A minimized window or invalid content size yields an empty rectangle.
    #[must_use]
    pub fn fit((w, h): (u32, u32), (cw, ch): (u32, u32)) -> Self {
        if w == 0 || h == 0 || cw == 0 || ch == 0 {
            return Self::default();
        }
        let (w, h, cw, ch) = (w as f64, h as f64, cw as f64, ch as f64);
        let scale = (w / cw).min(h / ch);
        let (width, height) = (cw * scale, ch * scale);
        Self {
            origin: [((w - width) * 0.5) as f32, ((h - height) * 0.5) as f32],
            size: [width as f32, height as f32],
        }
    }

    /// Convert the actual framebuffer rectangle to window event units.
    /// Recompute after resize or a display change. Rounded physical extents
    /// can produce different X and Y ratios even with one desktop scale.
    #[must_use]
    pub fn in_window(self, window: (u32, u32), pixels: (u32, u32)) -> Self {
        if window.0 == 0 || window.1 == 0 || pixels.0 == 0 || pixels.1 == 0 {
            return Self::default();
        }
        let convert = |v: [f32; 2]| {
            [
                (v[0] as f64 * window.0 as f64 / pixels.0 as f64) as f32,
                (v[1] as f64 * window.1 as f64 / pixels.1 as f64) as f32,
            ]
        };
        Self {
            origin: convert(self.origin),
            size: convert(self.size),
        }
    }

    /// Convert an absolute point in this rectangle's units to normalized UV.
    /// Points in letterbox bars, non-finite samples and empty regions miss.
    #[must_use]
    pub fn normalized(self, point: [f32; 2]) -> Option<[f32; 2]> {
        let mut uv = [0.; 2];
        for i in 0..2 {
            if !self.size[i].is_finite() || self.size[i] <= 0. {
                return None;
            }
            uv[i] = (point[i] - self.origin[i]) / self.size[i];
            if !(0.0..1.0).contains(&uv[i]) {
                return None;
            }
        }
        Some(uv)
    }
}

/// Sum relative device motion until the consumer takes its next input sample.
/// Retain the low bits of fractional events until the final f32 conversion.
/// Reset to default on capture, release, focus loss and each consumed sample.
#[derive(Clone, Copy, Debug, Default)]
pub struct RelativeMotion([f64; 2]);

impl RelativeMotion {
    /// Reject a zero sample or an unrepresentable pair without changing either axis.
    pub fn push(&mut self, [x, y]: [f32; 2]) -> bool {
        let total = [self.0[0] + f64::from(x), self.0[1] + f64::from(y)];
        if (x == 0. && y == 0.) || total.iter().any(|&v| !(v as f32).is_finite()) {
            return false;
        }
        self.0 = total;
        true
    }

    #[must_use]
    pub const fn delta(self) -> [f32; 2] {
        [self.0[0] as f32, self.0[1] as f32]
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn rounded_framebuffer_extents_track_the_presented_image() {
        for pixels in [
            (1001, 701),
            (1251, 876),
            (1502, 1052),
            (2002, 1402),
            (1800, 800),
        ] {
            let raster = Viewport::fit(pixels, (960, 540));
            let view = raster.in_window((1001, 701), pixels);
            let p = [
                (raster.origin[0] + raster.size[0] * 0.83) * 1001. / pixels.0 as f32,
                (raster.origin[1] + raster.size[1] * 0.24) * 701. / pixels.1 as f32,
            ];
            let [x, y] = view.normalized(p).unwrap();
            assert!((x - 0.83).abs() < 2e-6 && (y - 0.24).abs() < 2e-6);
            assert!(view.normalized([0., 0.]).is_none());
            assert!(view.normalized([f32::NAN, 0.]).is_none());
        }
        let v = Viewport::fit((1600, 900), (960, 540));
        assert_eq!(
            v.in_window((800, 450), (1600, 900))
                .normalized([400., 225.]),
            Some([0.5, 0.5])
        );
        assert_eq!(v.normalized([1600., 450.]), None);
        assert_eq!(v.in_window((0, 0), (1600, 900)).normalized([0., 0.]), None);
    }

    #[test]
    fn relative_samples_preserve_fractional_residuals_and_reject_invalid_pairs() {
        let mut r = RelativeMotion::default();
        r.push([16_777_216., -30.]);
        r.push([0.25, 0.125]);
        assert!(!r.push([f32::NAN, 1.]));
        r.push([-16_777_216., 30.]);
        assert_eq!(r.delta(), [0.25, 0.125]);
    }
}
