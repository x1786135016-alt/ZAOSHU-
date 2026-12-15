// This library operates only on copies of DXBC shader data. The original
// Windows process code from the Rust project is deliberately not linked.
use std::{panic::catch_unwind, sync::OnceLock};
extern crate self as shader_patcher;
pub mod error { #[derive(Debug)] pub enum Error { ReplLenChange } }
pub trait BinaryPatcher {
    fn patch(&self, data: &mut [u8], checksum: u128) -> Result<bool,error::Error>;
}
mod tone {
    include!("../../vendor/eotf/patcher.rs");
    pub fn kind(id:u128) -> i32 {
        if SDR2HDR_WHITELIST.contains(&id) {1} else if ALPHA_CORRECT_WHITELIST.contains(&id) {2} else {0}
    }
}
static PATTERNS:OnceLock<aho_corasick::AhoCorasick>=OnceLock::new();

/// Return 1 for an SDR transfer shader, 2 for a UI compensation shader.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn tone_type(digest:*const u8) -> i32 {
    let bytes=unsafe { std::ptr::read_unaligned(digest.cast::<[u8;16]>()) };
    tone::kind(u128::from_le_bytes(bytes))
}

/// Input is a private copy of a checked shader, including its DXBC header.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn tone_adjust(data:*mut u8,len:usize,gamma:f32,scale:f32,alpha:i32)->i32 {
    if data.is_null() || len<32 || !(0.1..=10.0).contains(&gamma) || !(0.001..=100.0).contains(&scale) {return -1;}
    catch_unwind(||{
        let b=unsafe {std::slice::from_raw_parts_mut(data,len)};
        if &b[..4]!=b"DXBC" || u32::from_le_bytes(b[24..28].try_into().unwrap()) as usize !=len {return -1;}
        let id=u128::from_le_bytes(b[4..20].try_into().unwrap());
        let kind=tone::kind(id);
        if kind==0 || kind==2 && (scale<=1.0 || alpha==0) {return 0;}
        let aho=PATTERNS.get_or_init(||tone::build_aho_corasick().unwrap());
        match tone::SimplePatcher::new(aho,gamma,scale,false,alpha==0).patch(b,id) {
            Ok(true)=>kind,_=>-1
        }
    }).unwrap_or(-1)
}
