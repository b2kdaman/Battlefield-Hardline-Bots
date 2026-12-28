use std::{collections::HashMap, path::Path, ptr};
use windows_sys::Win32::{
    Foundation::*,
    System::{Console::*, Diagnostics::ToolHelp::*, Threading::*},
    UI::WindowsAndMessaging::*,
};

pub fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain(Some(0)).collect()
}

pub struct Signal(HANDLE);
impl Signal {
    pub fn new(s: &str) -> std::io::Result<(Self, bool)> {
        unsafe {
            let h = CreateEventW(ptr::null(), 0, 0, wide(s).as_ptr());
            if h.is_null() {
                return Err(std::io::Error::last_os_error());
            }
            Ok((Self(h), GetLastError() == ERROR_ALREADY_EXISTS))
        }
    }
    pub fn set(&self) {
        unsafe {
            SetEvent(self.0);
        }
    }
    pub fn take(&self) -> bool {
        unsafe { WaitForSingleObject(self.0, 0) == WAIT_OBJECT_0 }
    }
}
impl Drop for Signal {
    fn drop(&mut self) {
        unsafe {
            CloseHandle(self.0);
        }
    }
}

pub fn error(s: &str) {
    unsafe {
        MessageBoxW(
            ptr::null_mut(),
            wide(s).as_ptr(),
            wide("Hardline Hub").as_ptr(),
            MB_ICONERROR,
        );
    }
}

const EXES: [&str; 5] = [
    r"xampp\mysql\bin\mysqld.exe",
    r"xampp\apache\bin\httpd.exe",
    r"Redirector\gosredirector.ea.com.exe",
    r"BFH-EMU\BlazeServerH.exe",
    r"Battlefield_BFH_Server\bfh_server_Final.exe",
];

#[derive(Default)]
pub struct Processes {
    pub online: [bool; 5],
    pub client: bool,
    pub launcher: bool,
    game_pids: Vec<u32>,
    pub game_window: Option<(usize, u32)>,
    game_area: i64,
    pub servers: Vec<u32>,
    pub windows: HashMap<usize, u32>,
    pub consoles: Vec<(usize, String, bool)>,
    targets: HashMap<u32, (u32, usize)>,
}
fn process_path(pid: u32) -> Option<String> {
    unsafe {
        let proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, 0, pid);
        if proc.is_null() {
            return None;
        }
        let mut buf = [0u16; 1024];
        let mut len = buf.len() as u32;
        let ok = QueryFullProcessImageNameW(proc, 0, buf.as_mut_ptr(), &mut len);
        CloseHandle(proc);
        (ok != 0).then(|| String::from_utf16_lossy(&buf[..len as usize]))
    }
}

unsafe extern "system" fn collect(hwnd: HWND, arg: LPARAM) -> i32 {
    // EnumWindows invokes this callback synchronously on our thread.
    unsafe {
        let p = &mut *(arg as *mut Processes);
        let mut pid = 0;
        GetWindowThreadProcessId(hwnd, &mut pid);
        let game = p.game_pids.contains(&pid);
        if (game || p.targets.contains_key(&pid))
            && GetWindow(hwnd, GW_OWNER).is_null()
            && GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW as i32 == 0
            && (game || GetWindowTextLengthW(hwnd) > 0)
        {
            let mut class = [0u16; 64];
            let len = GetClassNameW(hwnd, class.as_mut_ptr(), 64);
            // Leave crash prompts and modal dialogs visible.
            let class = String::from_utf16_lossy(&class[..len as usize]);
            if game {
                let mut r = RECT::default();
                if IsWindowVisible(hwnd) != 0
                    && GetWindowLongW(hwnd, GWL_STYLE) & WS_DISABLED as i32 == 0
                    && GetClientRect(hwnd, &mut r) != 0
                    && game_surface(&class, r.right, r.bottom)
                {
                    let area = i64::from(r.right) * i64::from(r.bottom);
                    if area > p.game_area {
                        p.game_area = area;
                        p.game_window = Some((hwnd as usize, pid));
                    }
                }
            } else if class != "#32770" {
                p.windows.insert(hwnd as usize, pid);
            }
        }
    }
    1
}

fn game_surface(class: &str, width: i32, height: i32) -> bool {
    width >= 480
        && height >= 270
        && !class.is_empty()
        && !matches!(class, "#32770" | "ConsoleWindowClass")
        && !class.to_ascii_lowercase().contains("splash")
}

impl Processes {
    pub fn read(root: &Path) -> Self {
        let mut p = Self::default();
        let expected = EXES.map(|s| root.join("BF-Portable").join(s));
        unsafe {
            let snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
            if snapshot == INVALID_HANDLE_VALUE {
                return p;
            }
            let mut item = PROCESSENTRY32W {
                dwSize: size_of::<PROCESSENTRY32W>() as u32,
                ..Default::default()
            };
            let mut more = Process32FirstW(snapshot, &mut item);
            while more != 0 {
                let pid = item.th32ProcessID;
                let name = String::from_utf16_lossy(
                    item.szExeFile.split(|x| *x == 0).next().unwrap_or_default(),
                )
                .to_ascii_lowercase();
                if matches!(name.as_str(), "bfh.exe" | "bfhcte.exe" | "lanbfh.exe") {
                    p.client = true;
                    if process_path(pid).is_some_and(|path| {
                        path.eq_ignore_ascii_case(&root.join(&name).to_string_lossy())
                    }) {
                        p.game_pids.push(pid);
                    }
                } else if name == "bfulauncher.exe"
                    && let Some(path) = process_path(pid)
                    && path.eq_ignore_ascii_case(&root.join("BFUlauncher.exe").to_string_lossy())
                {
                    p.launcher = true;
                }
                if let Some(i) = EXES
                    .iter()
                    .position(|s| s.rsplit('\\').next().unwrap().eq_ignore_ascii_case(&name))
                    && let Some(path) = process_path(pid)
                    && path.eq_ignore_ascii_case(&expected[i].to_string_lossy())
                {
                    p.online[i] = true;
                    if i == 4 {
                        p.servers.push(pid)
                    }
                    p.targets.insert(pid, (item.th32ParentProcessID, i));
                }
                more = Process32NextW(snapshot, &mut item);
            }
            CloseHandle(snapshot);
            EnumWindows(Some(collect), &mut p as *mut Self as isize);
            // A console host belongs to Windows, not the game's process. Only
            // manage dedicated classic consoles. Never hide a shared terminal.
            for (&pid, &(parent, i)) in &p.targets {
                if i == 1 || AttachConsole(pid) == 0 {
                    continue;
                }
                let hwnd = GetConsoleWindow();
                let mut ids = [0u32; 16];
                let n = GetConsoleProcessList(ids.as_mut_ptr(), 16) as usize;
                let mut cls = [0u16; 64];
                let len = GetClassNameW(hwnd, cls.as_mut_ptr(), 64);
                let own = n > 0
                    && n <= ids.len()
                    && ids[..n].iter().all(|&id| {
                        id == std::process::id()
                            || p.targets.contains_key(&id)
                            || (i == 0
                                && id == parent
                                && process_path(id)
                                    .is_some_and(|s| s.to_ascii_lowercase().ends_with(r"\cmd.exe")))
                    });
                let class = String::from_utf16_lossy(&cls[..len as usize]);
                p.consoles.push((i, class.clone(), own));
                if own && class == "ConsoleWindowClass" {
                    let mut owner = 0;
                    GetWindowThreadProcessId(hwnd, &mut owner);
                    p.windows.insert(hwnd as usize, owner);
                }
                FreeConsole();
            }
        }
        p
    }
}

#[derive(Default)]
pub struct Windows {
    hidden: HashMap<usize, (u32, SHOW_WINDOW_CMD)>,
    pub show: bool,
}
impl Windows {
    pub fn apply(&mut self, p: &Processes) {
        self.hidden.retain(|h, v| p.windows.get(h) == Some(&v.0));
        if self.show {
            self.restore();
            return;
        }
        for (&h, &owner) in &p.windows {
            let hwnd = h as HWND;
            unsafe {
                if IsWindowVisible(hwnd) != 0 {
                    let was = if IsIconic(hwnd) != 0 {
                        SW_SHOWMINNOACTIVE
                    } else {
                        SW_SHOWNA
                    };
                    if ShowWindowAsync(hwnd, SW_HIDE) != 0 {
                        self.hidden.entry(h).or_insert((owner, was));
                    }
                }
            }
        }
    }
    pub fn count(&self) -> usize {
        self.hidden.len()
    }
    // The view has finished its shutdown sequence. A surviving shared
    // console must not jump onto the desktop. Keep Drop for view failures.
    pub fn finish(&mut self) {
        self.hidden.clear();
    }
    fn restore(&mut self) {
        for (h, (pid, was)) in self.hidden.drain() {
            unsafe {
                let mut now = 0;
                GetWindowThreadProcessId(h as HWND, &mut now);
                if pid == now && pid != 0 {
                    ShowWindowAsync(h as HWND, was);
                }
            }
        }
    }
}
impl Drop for Windows {
    fn drop(&mut self) {
        self.restore();
    }
}

#[cfg(test)]
mod tests {
    use super::{Windows, game_surface};
    #[test]
    fn clean_close_forgets_hidden_windows() {
        let mut windows = Windows::default();
        windows.hidden.insert(1, (1, 0));
        windows.finish();
        assert_eq!(windows.count(), 0);
    }
    #[test]
    fn focus_excludes_prompts_and_splash_screens() {
        assert!(game_surface("Game", 1280, 720));
        assert!(!game_surface("Game", 0, 0));
        assert!(!game_surface("#32770", 1024, 768));
        assert!(!game_surface("ConsoleWindowClass", 1024, 768));
        assert!(!game_surface("SplashScreen", 1280, 720));
    }
}
