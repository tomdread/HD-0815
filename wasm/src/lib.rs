// SPDX-License-Identifier: MPL-2.0
// Rust provides the allocator and compiler math builtins. The worklet entry
// points are exported directly by bridge.cpp.
mod libc_shim;

#[unsafe(no_mangle)]
pub unsafe extern "C" fn web_alloc(len: usize) -> *mut u8 {
    unsafe { libc_shim::shims::calloc(1, len.max(1)) }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn web_free(ptr: *mut u8, _len: usize) {
    unsafe { libc_shim::shims::free(ptr) }
}
