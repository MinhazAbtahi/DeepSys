#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

use std::io::ErrorKind;
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::sync::Mutex;
use std::time::Duration;

use tauri::{AppHandle, Manager, RunEvent};

#[cfg(windows)]
use std::os::windows::process::CommandExt;

/** CREATE_NO_WINDOW — hide console for background telemetry process */
#[cfg(windows)]
const CREATE_NO_WINDOW: u32 = 0x0800_0000;

type DeepsysChild = Mutex<Option<Child>>;

fn port_has_listener(port: u16) -> bool {
    use std::net::{SocketAddr, TcpStream};
    let Ok(addr) = format!("127.0.0.1:{port}").parse::<SocketAddr>() else {
        return false;
    };
    TcpStream::connect_timeout(&addr, Duration::from_millis(200)).is_ok()
}

fn resolve_deepsys_exe() -> Option<PathBuf> {
    if let Ok(env_path) = std::env::var("DEEPSYS_EXE") {
        let p = PathBuf::from(env_path.trim());
        if p.is_file() {
            return Some(p);
        }
    }

    let exe = std::env::current_exe().ok()?;
    let dir = exe.parent()?;

    let resources = dir.join("resources").join("deepsys.exe");
    if resources.is_file() {
        return Some(resources);
    }

    let alongside = dir.join("deepsys.exe");
    if alongside.is_file() {
        return Some(alongside);
    }

    None
}

#[cfg(windows)]
fn spawn_deepsys_hidden(path: &Path) -> std::io::Result<Child> {
    Command::new(path)
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .creation_flags(CREATE_NO_WINDOW)
        .spawn()
}

#[cfg(not(windows))]
fn spawn_deepsys_hidden(path: &Path) -> std::io::Result<Child> {
    Command::new(path)
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()
}

fn try_start_deepsys(app: &AppHandle) {
    const WS_PORT: u16 = 8765;

    if port_has_listener(WS_PORT) {
        #[cfg(debug_assertions)]
        eprintln!("[deepsys] port {WS_PORT} already open — skipping spawn");
        return;
    }

    let Some(bin) = resolve_deepsys_exe() else {
        #[cfg(debug_assertions)]
        eprintln!("[deepsys] deepsys.exe not found (set DEEPSYS_EXE or bundle resources/deepsys.exe)");
        return;
    };

    match spawn_deepsys_hidden(&bin) {
        Ok(child) => {
            #[cfg(debug_assertions)]
            eprintln!("[deepsys] started {}", bin.display());
            if let Some(lock) = app.try_state::<DeepsysChild>() {
                if let Ok(mut slot) = lock.lock() {
                    *slot = Some(child);
                }
            }
        }
        Err(e) if e.kind() == ErrorKind::NotFound => {
            #[cfg(debug_assertions)]
            eprintln!("[deepsys] executable missing: {}", bin.display());
        }
        Err(e) => {
            #[cfg(debug_assertions)]
            eprintln!("[deepsys] spawn failed: {e}");
        }
    }
}

fn stop_managed_deepsys(app: &AppHandle) {
    let Some(lock) = app.try_state::<DeepsysChild>() else {
        return;
    };
    let Ok(mut slot) = lock.lock() else {
        return;
    };
    if let Some(mut child) = slot.take() {
        let _ = child.kill();
        let _ = child.wait();
        #[cfg(debug_assertions)]
        eprintln!("[deepsys] stopped managed child process");
    }
}

fn main() {
    tauri::Builder::default()
        .plugin(
            tauri_plugin_autostart::Builder::new()
                .app_name("DeepSys Overlay")
                .build(),
        )
        .setup(|app| {
            app.manage(DeepsysChild::new(None));
            try_start_deepsys(app.handle());
            Ok(())
        })
        .build(tauri::generate_context!())
        .expect("error while building tauri application")
        .run(|app_handle, event| {
            if let RunEvent::Exit = event {
                stop_managed_deepsys(app_handle);
            }
        });
}
