use crate::host::Processes;
use serde_json::{Value, json};
use std::{
    fs::{self, File},
    io::{Read, Seek, SeekFrom},
    path::Path,
    time::{Duration, SystemTime},
};

fn recent_file(path: &Path, seconds: u64) -> bool {
    fs::metadata(path)
        .and_then(|m| m.modified())
        .ok()
        .and_then(|t| t.elapsed().ok())
        .is_some_and(|age| age < Duration::from_secs(seconds))
}

fn summary(s: &Value, pids: &[u32]) -> Option<Value> {
    let pid = s["session"]
        .as_str()?
        .split('-')
        .nth(1)?
        .parse::<u32>()
        .ok()?;
    if !pids.contains(&pid) {
        return None;
    }
    let bots = s["bots"].as_array()?;
    let mut styles = [0u32; 4];
    for bot in bots {
        if let Some(index) = ["Assault", "Cautious", "Mobile", "Support"]
            .iter()
            .position(|&k| bot["style"] == k)
        {
            styles[index] += 1;
        }
    }
    Some(json!({
        "map":s["map"], "bots":bots.len(), "styles":styles,
        "vehicles":bots.iter().filter(|b|b["vehicle"].as_str().is_some_and(|v|!v.is_empty())).count(),
        "queued":s["work"]["queued"], "pressure":s["work"]["pressure"],
        "jams":s["driving"]["jams"],"recovered":s["driving"]["recovered"]
    }))
}
fn performance(line: &str) -> Option<Value> {
    let (when, stats) = line.split_once(" perfmin: ")?;
    let number = |key: &str| {
        stats
            .split_once(key)?
            .1
            .split(|c: char| !c.is_ascii_digit() && c != '.')
            .next()?
            .parse::<f64>()
            .ok()
    };
    Some(
        json!({"time":when,"hz":stats.split_once(' ')?.0.parse::<u32>().ok()?,
        "cost":number("bot code ")?,"worst":number("worst ")?,"shed":number("shedding ")?,
        "roster":stats.rsplit_once("; ")?.1.split_once(' ')?.0.parse::<u32>().ok()?}),
    )
}

#[derive(Default)]
pub struct Monitor {
    last_pid: Option<u32>,
    perf: Option<(String, Value, SystemTime)>,
    checked: Option<SystemTime>,
    build: bool,
}
impl Monitor {
    pub fn sample(&mut self, root: &Path, p: &Processes) -> Value {
        let dir = root.join(r"BF-Portable\Battlefield_BFH_Server");
        let live = dir.join("Thugbot_live.25200.json");
        let watch = dir.join("Thugbot_live.watch");
        if p.online[4] && !recent_file(&watch, 7) {
            let _ = fs::write(&watch, b"");
        }
        let state = recent_file(&live, 7)
            .then(|| fs::read(&live).ok())
            .flatten()
            .and_then(|b| serde_json::from_slice::<Value>(&b).ok());
        let data = state.as_ref().and_then(|v| summary(v, &p.servers));
        let pid = data.as_ref().and_then(|_| {
            state.as_ref()?["session"]
                .as_str()?
                .split('-')
                .nth(1)?
                .parse::<u32>()
                .ok()
        });
        let log = dir.join("Thugbot_25200.log");
        if pid != self.last_pid {
            self.perf = None;
            self.checked = None;
            self.last_pid = pid;
        }
        if self
            .checked
            .is_none_or(|x| x.elapsed().unwrap_or_default().as_secs() >= 10)
        {
            self.checked = Some(SystemTime::now());
            let installed = dir.join("ThugbotCore.25200.loaded.dll");
            self.build = fs::read(root.join(r"_modfiles\ThugbotHardline-V0.5\out\ThugbotCore.dll"))
                .ok()
                .is_some_and(|pkg| {
                    !pkg.is_empty() && fs::read(installed).is_ok_and(|dll| dll == pkg)
                });
            if pid.is_some()
                && recent_file(&log, 30)
                && let Ok(mut f) = File::open(log)
                && let Ok(meta) = f.metadata()
            {
                let _ = f.seek(SeekFrom::Start(meta.len().saturating_sub(1_500_000)));
                let mut bytes = Vec::new();
                if f.take(2_000_000).read_to_end(&mut bytes).is_ok() {
                    let tail = String::from_utf8_lossy(&bytes);
                    if let Some(line) = tail.lines().rev().find(|line| line.contains(" perfmin: "))
                        && let Some(value) = performance(line)
                        && self.perf.as_ref().is_none_or(|(last, _, _)| last != line)
                    {
                        self.perf = Some((line.to_owned(), value, SystemTime::now()));
                    }
                }
            }
        }
        let perf = self
            .perf
            .as_ref()
            .filter(|(_, _, at)| at.elapsed().unwrap_or_default().as_secs() < 90)
            .map(|(_, v, _)| v);
        json!({"online":p.online,"client":p.client,"launcher":p.launcher,"gameWindow":p.game_window,"live":data,"perf":perf,"matching":pid.is_some() && self.build})
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn launcher_is_not_the_game() {
        let mut monitor = Monitor::default();
        let mut p = Processes::default();
        p.launcher = true;
        let root = Path::new("absent-test-root");
        let state = monitor.sample(root, &p);
        assert_eq!(state["launcher"], true);
        assert_eq!(state["client"], false);
        p.client = true;
        assert_eq!(monitor.sample(root, &p)["client"], true);
    }
    #[test]
    fn match_process() {
        let snap = json!({"session":"25200-42-12","bots":[{"style":"Mobile","vehicle":"SUV"},{"style":"Support","vehicle":""}]});
        assert!(summary(&snap, &[99]).is_none());
        assert!(summary(&json!({}), &[42]).is_none());
        let a = summary(&snap, &[42]).unwrap();
        assert_eq!(a["styles"], json!([0, 0, 1, 1]));
        assert_eq!(a["vehicles"], 1);
    }
    #[test]
    fn perf() {
        let a=performance("22:09:44 perfmin: 60 ticks a second, bot code 5.60 ms a frame (worst 19), longest gap between ticks 33 ms, 1710 rays a frame, shedding 0% of the time; 63 bots").unwrap();
        assert_eq!(a["cost"], 5.6);
        assert_eq!(a["roster"], 63);
        assert!(performance("broken perfmin: 4").is_none());
    }
}
