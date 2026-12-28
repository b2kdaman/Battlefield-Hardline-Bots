#![windows_subsystem = "windows"]
mod host;
mod monitor;
use host::{Processes, Signal, Windows};
use std::{
    env, fs,
    io::{self, Write},
    os::windows::process::CommandExt,
    path::{Path, PathBuf},
    process::{Command, Stdio},
    thread,
    time::{Duration, Instant},
};
use windows_sys::Win32::System::Threading::CREATE_NO_WINDOW;

fn run(dir: &Path, test: bool) -> io::Result<()> {
    let root = dir
        .parent()
        .and_then(Path::parent)
        .ok_or_else(|| io::Error::other("Keep the app under BFH\\_modfiles\\HardlineHub"))?;
    let (focus, existing) = Signal::new(r"Local\HardlineHub.BFH.Focus")?;
    let (toggle, _) = Signal::new(r"Local\HardlineHub.BFH.Toggle")?;
    if env::args().any(|s| s == "--windows") {
        if existing {
            toggle.set()
        }
        return Ok(());
    }
    if existing && !test {
        focus.set();
        return Ok(());
    }
    if !root
        .join(r"_modfiles\ThugbotHardline-V0.5\Thugbot-Launcher.ps1")
        .is_file()
        || !dir.join("Hub.ps1").is_file()
        || !dir.join("Hub.xaml").is_file()
    {
        return Err(io::Error::other(
            "The installed Thugbot launcher or Hub view is missing. Check the BFH _modfiles directory.",
        ));
    }
    let shell = PathBuf::from(env::var_os("SystemRoot").unwrap())
        .join(r"System32\WindowsPowerShell\v1.0\powershell.exe");
    let mut cmd = Command::new(shell);
    cmd.current_dir(dir)
        .creation_flags(CREATE_NO_WINDOW)
        .stdin(Stdio::piped())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .args([
            "-NoProfile",
            "-NonInteractive",
            "-STA",
            "-ExecutionPolicy",
            "Bypass",
            "-File",
        ])
        .arg(dir.join("Hub.ps1"));
    if test {
        fs::write(dir.join("test-failure.txt"), "")?;
        cmd.arg("-TestHub");
        cmd.stderr(fs::File::create(dir.join("test-errors.txt"))?);
    }
    let mut child = cmd.spawn()?;
    let mut pipe = child.stdin.take().unwrap();
    let mut monitor = monitor::Monitor::default();
    let mut windows = Windows::default();
    let start = Instant::now();
    loop {
        if let Some(code) = child.try_wait()? {
            return if code.success() {
                windows.finish();
                Ok(())
            } else {
                Err(io::Error::other(format!(
                    "The Thugbot view exited with {code}. Check the installed launcher and Hub.ps1."
                )))
            };
        }
        if test && start.elapsed().as_secs() > 35 {
            let _ = child.kill();
            return Err(io::Error::other("View test timed out"));
        }
        let p = Processes::read(root);
        if test {
            fs::write(
                dir.join("test-windows.txt"),
                format!(
                    "Matched windows {}. Console types {:?}",
                    p.windows.len(),
                    p.consoles
                ),
            )?;
        }
        if !test {
            if toggle.take() {
                windows.show = !windows.show;
            }
            windows.apply(&p);
        }
        let mut item = monitor.sample(root, &p);
        item["hidden"] = windows.count().into();
        item["show"] = windows.show.into();
        item["activate"] = (!test && focus.take()).into();
        if writeln!(pipe, "{item}").is_err() {
            let status = child.wait()?;
            if !status.success() {
                return Err(io::Error::other("The Thugbot window could not open."));
            }
            windows.finish();
            break;
        }
        for _ in 0..10 {
            thread::sleep(Duration::from_millis(150));
            if child.try_wait()?.is_some() {
                break;
            }
        }
    }
    Ok(())
}
fn main() {
    let exe = env::current_exe().expect("Hub location");
    let dir = exe.parent().unwrap();
    let test = env::args().any(|s| s == "--check");
    if let Err(e) = run(dir, test) {
        if test {
            let _ = fs::write(dir.join("test-failure.txt"), e.to_string());
        } else {
            host::error(&e.to_string());
        }
        std::process::exit(1)
    }
}
