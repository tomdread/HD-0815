// SPDX-License-Identifier: MPL-2.0
// Allocator and minimal math shims for wasm32-unknown-unknown builds of HD-0815.

#[cfg(target_arch = "wasm32")]
pub mod shims {
    use std::alloc::{Layout, alloc, alloc_zeroed, dealloc};

    const HEADER: usize = 16;

    #[unsafe(no_mangle)]
    pub unsafe extern "C" fn malloc(size: usize) -> *mut u8 {
        let Some(alloc_size) = size.checked_add(HEADER) else {
            return std::ptr::null_mut();
        };
        let Ok(layout) = Layout::from_size_align(alloc_size.max(HEADER), 16) else {
            return std::ptr::null_mut();
        };
        let raw = unsafe { alloc(layout) };
        if raw.is_null() {
            return std::ptr::null_mut();
        }
        unsafe {
            *(raw as *mut usize) = alloc_size.max(HEADER);
            raw.add(HEADER)
        }
    }

    #[unsafe(no_mangle)]
    pub unsafe extern "C" fn calloc(nmemb: usize, size: usize) -> *mut u8 {
        let Some(total) = nmemb.checked_mul(size) else {
            return std::ptr::null_mut();
        };
        let Some(alloc_size) = total.checked_add(HEADER) else {
            return std::ptr::null_mut();
        };
        let Ok(layout) = Layout::from_size_align(alloc_size.max(HEADER), 16) else {
            return std::ptr::null_mut();
        };
        let raw = unsafe { alloc_zeroed(layout) };
        if raw.is_null() {
            return std::ptr::null_mut();
        }
        unsafe {
            *(raw as *mut usize) = alloc_size.max(HEADER);
            raw.add(HEADER)
        }
    }

    #[unsafe(no_mangle)]
    pub unsafe extern "C" fn realloc(ptr: *mut u8, new_size: usize) -> *mut u8 {
        if ptr.is_null() {
            return unsafe { malloc(new_size) };
        }
        if new_size == 0 {
            unsafe { free(ptr) };
            return std::ptr::null_mut();
        }
        let old_alloc_size = unsafe { *(ptr.sub(HEADER) as *const usize) };
        let old_payload = old_alloc_size.saturating_sub(HEADER);
        let next = unsafe { malloc(new_size) };
        if next.is_null() {
            return std::ptr::null_mut();
        }
        let copy_len = old_payload.min(new_size);
        unsafe {
            std::ptr::copy_nonoverlapping(ptr, next, copy_len);
            free(ptr);
        }
        next
    }

    #[unsafe(no_mangle)]
    pub unsafe extern "C" fn free(ptr: *mut u8) {
        if ptr.is_null() {
            return;
        }
        unsafe {
            let raw = ptr.sub(HEADER);
            let alloc_size = *(raw as *const usize);
            if let Ok(layout) = Layout::from_size_align(alloc_size, 16) {
                dealloc(raw, layout);
            }
        }
    }

    #[unsafe(no_mangle)]
    pub extern "C" fn fabsf(x: f32) -> f32 {
        x.abs()
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn fabs(x: f64) -> f64 {
        x.abs()
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn floorf(x: f32) -> f32 {
        x.floor()
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn floor(x: f64) -> f64 {
        x.floor()
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn ceilf(x: f32) -> f32 {
        x.ceil()
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn ceil(x: f64) -> f64 {
        x.ceil()
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn sqrtf(x: f32) -> f32 {
        x.sqrt()
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn sqrt(x: f64) -> f64 {
        x.sqrt()
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn roundf(x: f32) -> f32 {
        if x >= 0.0 {
            (x + 0.5).floor()
        } else {
            -((-x) + 0.5).floor()
        }
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn round(x: f64) -> f64 {
        if x >= 0.0 {
            (x + 0.5).floor()
        } else {
            -((-x) + 0.5).floor()
        }
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn lroundf(x: f32) -> isize {
        roundf(x) as isize
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn lround(x: f64) -> isize {
        round(x) as isize
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn copysignf(x: f32, y: f32) -> f32 {
        x.copysign(y)
    }
    #[unsafe(no_mangle)]
    pub extern "C" fn copysign(x: f64, y: f64) -> f64 {
        x.copysign(y)
    }

    #[inline(never)]
    pub fn _keep_libm(x: f32, d: f64) -> f64 {
        (x.sin()
            + x.cos()
            + x.tan()
            + x.tanh()
            + x.cosh()
            + x.exp()
            + x.exp2()
            + x.ln()
            + x.log10()
            + x.powf(1.5)) as f64
            + d.sin()
            + d.cos()
            + d.tan()
            + d.tanh()
            + d.cosh()
            + d.exp()
            + d.exp2()
            + d.ln()
            + d.log10()
            + d.powf(1.5)
    }
}
