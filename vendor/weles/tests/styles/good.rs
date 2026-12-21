//! Crate.
use std::io;

/// A thing.
#[derive(Debug, Clone)]
pub struct Thing<'a> {
    name: &'a str,
}

const LIMIT: usize = 3;

impl<'a> Thing<'a> {
    fn name(&self) -> &'a str {
        let c = 'x';
        let (a, b) = (1, 2);
        println!(
            "{} {}",
            a, b
        );
        match a {
            1 => self.name,
            _ => "none",
        }
    }
}
