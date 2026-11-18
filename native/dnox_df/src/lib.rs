//! Alpha D-NOX neural core.
//!
//! A small, panic-safe C API around DeepFilterNet3 (`deep_filter` crate, tract runtime).
//! Every exported function catches Rust panics so that a problem inside the neural
//! engine can never unwind into (and crash) the host DAW.
//!
//! The engine always runs at 48 kHz, mono, with frames of `dnox_df_frame_size()` samples
//! (480 = 10 ms). Resampling and channel handling are done on the C++ side.

use std::panic::{catch_unwind, AssertUnwindSafe};
use std::ptr;

use df::tract::{DfParams, DfTract, ReduceMask, RuntimeParams};
use ndarray::{ArrayView2, ArrayViewMut2};

/// Opaque handle handed to C/C++.
pub struct DnoxDf {
    m: DfTract,
    frame: usize,
    failed: bool,
}

const MIN_DB_NATURAL: f32 = -15.0;
const MAX_DB_ERB: f32 = 35.0;
const MAX_DB_DF: f32 = 35.0;

fn build() -> Option<DnoxDf> {
    let rp = RuntimeParams::default_with_ch(1)
        // No attenuation limit inside the network: the amount of reduction is applied
        // sample-accurately on the C++ side (broadband or per band).
        .with_atten_lim(100.0)
        .with_thresholds(MIN_DB_NATURAL, MAX_DB_ERB, MAX_DB_DF)
        .with_post_filter(0.0)
        .with_mask_reduce(ReduceMask::MAX);
    let m = DfTract::new(DfParams::default(), &rp).ok()?;
    let frame = m.hop_size;
    Some(DnoxDf {
        m,
        frame,
        failed: false,
    })
}

/// Creates a new DeepFilterNet3 instance (model embedded in the binary).
/// Returns NULL on failure. This is slow (model graph optimisation): never call it
/// from the audio thread.
#[no_mangle]
pub extern "C" fn dnox_df_create() -> *mut DnoxDf {
    match catch_unwind(build) {
        Ok(Some(st)) => Box::into_raw(Box::new(st)),
        _ => ptr::null_mut(),
    }
}

/// Creates an independent copy of an existing instance (much faster than
/// `dnox_df_create`, the model graph is shared/cloned). Returns NULL on failure.
#[no_mangle]
pub unsafe extern "C" fn dnox_df_clone(st: *const DnoxDf) -> *mut DnoxDf {
    if st.is_null() {
        return ptr::null_mut();
    }
    let src = &*st;
    // NOTE: only clone instances that have not processed audio yet (the clone copies
    // the full streaming state). `DfTract::init()` must not be called again here: it
    // does not clear every rolling buffer.
    match catch_unwind(AssertUnwindSafe(|| {
        let m = src.m.clone();
        Some(DnoxDf {
            m,
            frame: src.frame,
            failed: false,
        })
    })) {
        Ok(Some(c)) => Box::into_raw(Box::new(c)),
        _ => ptr::null_mut(),
    }
}

/// Frees an instance created by `dnox_df_create` / `dnox_df_clone`.
#[no_mangle]
pub unsafe extern "C" fn dnox_df_free(st: *mut DnoxDf) {
    if !st.is_null() {
        let _ = catch_unwind(AssertUnwindSafe(|| drop(Box::from_raw(st))));
    }
}

/// Frame (hop) size in samples at 48 kHz.
#[no_mangle]
pub unsafe extern "C" fn dnox_df_frame_size(st: *const DnoxDf) -> usize {
    if st.is_null() {
        return 0;
    }
    (*st).frame
}

/// Internal sample rate of the network.
#[no_mangle]
pub unsafe extern "C" fn dnox_df_sample_rate(st: *const DnoxDf) -> usize {
    if st.is_null() {
        return 0;
    }
    (*st).m.sr
}

/// Algorithmic delay (in samples at 48 kHz) between an input sample and the
/// corresponding output sample: STFT overlap (fft - hop) + network lookahead.
#[no_mangle]
pub unsafe extern "C" fn dnox_df_latency(st: *const DnoxDf) -> usize {
    if st.is_null() {
        return 0;
    }
    let m = &(*st).m;
    (m.fft_size - m.hop_size) + m.lookahead * m.hop_size
}

/// Sets the processing character.
///   focus = 0 -> NATURAL: no post-filter, only clearly noise-only frames are muted.
///   focus = 1 -> FOCUS:   post-filter on (stronger suppression between words),
///                         more frames are treated as noise-only.
#[no_mangle]
pub unsafe extern "C" fn dnox_df_set_character(st: *mut DnoxDf, focus: i32) {
    if st.is_null() {
        return;
    }
    let s = &mut *st;
    let _ = catch_unwind(AssertUnwindSafe(|| {
        if focus != 0 {
            s.m.set_pf_beta(0.03);
            s.m.min_db_thresh = -10.0;
        } else {
            s.m.set_pf_beta(0.0);
            s.m.min_db_thresh = MIN_DB_NATURAL;
        }
    }));
}

/// Processes exactly one frame (`dnox_df_frame_size()` samples).
/// `lsnr` (optional) receives the network's local SNR estimate in dB.
/// Returns 0 on success, -1 on failure (output is then a copy of the input).
/// After a failure the instance stays in pass-through mode.
#[no_mangle]
pub unsafe extern "C" fn dnox_df_process(
    st: *mut DnoxDf,
    input: *const f32,
    output: *mut f32,
    lsnr: *mut f32,
) -> i32 {
    if st.is_null() || input.is_null() || output.is_null() {
        return -1;
    }
    let s = &mut *st;
    let n = s.frame;
    if s.failed {
        ptr::copy(input, output, n);
        return -1;
    }
    let res = catch_unwind(AssertUnwindSafe(|| {
        let inp = ArrayView2::from_shape_ptr((1, n), input);
        let out = ArrayViewMut2::from_shape_ptr((1, n), output);
        s.m.process(inp, out)
    }));
    match res {
        Ok(Ok(v)) => {
            if !lsnr.is_null() {
                *lsnr = v;
            }
            0
        }
        _ => {
            s.failed = true;
            ptr::copy(input, output, n);
            -1
        }
    }
}
