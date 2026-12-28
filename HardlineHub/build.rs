fn main() {
    println!("cargo:rerun-if-changed=Hub.rc");
    println!("cargo:rerun-if-changed=HardlineHub.ico");
    embed_resource::compile("Hub.rc", embed_resource::NONE)
        .manifest_required()
        .expect("Could not embed the Hub icon");
}
