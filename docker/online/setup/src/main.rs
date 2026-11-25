//! The installer of Project Alice Engine. Everything it installs is attached to the end of this program, so it needs no internet.
//! Built with:  victoria2-setup --pack GAME_FOLDER OUTPUT.exe
//! The copy that stays in the game folder has nothing attached and only uninstalls.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod find;
mod install;

use eframe::egui::{self, Color32, RichText};
use std::path::PathBuf;
use std::sync::{Arc, Mutex};

const NAME: &str = "Project Alice Engine";

#[derive(Clone, PartialEq)]
enum Page {
    Welcome,
    Working,
    Done,
    AskRemove,
    Removed,
    Failed(String),
}

struct Shared {
    page: Page,
    progress: f32,
}

struct App {
    shared: Arc<Mutex<Shared>>,
    folder: Option<PathBuf>,
    picked_wrong: bool,
    desktop: bool,
    picture: egui::TextureHandle,
}

const GOLD: Color32 = Color32::from_rgb(0xc4, 0x9a, 0x55);
const CREAM: Color32 = Color32::from_rgb(0xf3, 0xe8, 0xd5);
const DIM: Color32 = Color32::from_rgb(0xb9, 0xa6, 0x8a);

fn style(ctx: &egui::Context) {
    let mut v = egui::Visuals::dark();
    v.panel_fill = Color32::from_rgb(0x1b, 0x0d, 0x08);
    v.override_text_color = Some(CREAM);
    let button = Color32::from_rgb(0x7a, 0x2b, 0x1c);
    for w in [&mut v.widgets.inactive, &mut v.widgets.hovered, &mut v.widgets.active] {
        w.weak_bg_fill = button;
        w.bg_fill = button;
        w.bg_stroke = egui::Stroke::new(1.0, GOLD);
    }
    v.widgets.hovered.weak_bg_fill = Color32::from_rgb(0x97, 0x38, 0x25);
    v.selection.bg_fill = GOLD;
    ctx.set_visuals(v);
    let mut s = (*ctx.style()).clone();
    s.spacing.item_spacing = egui::vec2(10.0, 10.0);
    s.spacing.button_padding = egui::vec2(18.0, 9.0);
    for font in s.text_styles.values_mut() {
        font.size = (font.size * 1.2_f32).round();
    }
    ctx.set_style(s);
}

impl App {
    fn new(cc: &eframe::CreationContext, page: Page, folder: Option<PathBuf>) -> App {
        style(&cc.egui_ctx);
        let picture = image::load_from_memory(include_bytes!("../picture.png")).expect("picture").to_rgba8();
        let size = [picture.width() as usize, picture.height() as usize];
        let picture = egui::ColorImage::from_rgba_unmultiplied(size, &picture);
        App {
            shared: Arc::new(Mutex::new(Shared { page, progress: 0.0 })),
            folder,
            picked_wrong: false,
            desktop: true,
            picture: cc.egui_ctx.load_texture("picture", picture, Default::default()),
        }
    }

    fn work(&self, ctx: &egui::Context, removing: bool) {
        let Some(folder) = self.folder.clone() else { return };
        if !install::is_writable(&folder) && install::restart_elevated(&folder, removing) {
            std::process::exit(0);
        }
        let (shared, ctx, desktop) = (self.shared.clone(), ctx.clone(), self.desktop);
        shared.lock().unwrap().page = Page::Working;
        std::thread::spawn(move || {
            let progress = |p: f32| {
                shared.lock().unwrap().progress = p;
                ctx.request_repaint();
            };
            let result = if removing { install::remove(&folder) } else { install::install(&folder, desktop, &progress) };
            shared.lock().unwrap().page = match result {
                Ok(()) if removing => Page::Removed,
                Ok(()) => Page::Done,
                Err(e) => Page::Failed(e),
            };
            ctx.request_repaint();
        });
    }

    fn pick(&mut self) {
        #[cfg(windows)]
        if let Some(folder) = rfd::FileDialog::new().set_title("Choose the Victoria 2 folder (the one with v2game.exe in it)").pick_folder() {
            match find::game_in(&folder) {
                Some(found) => {
                    self.folder = Some(found);
                    self.picked_wrong = false;
                }
                None => self.picked_wrong = true,
            }
        }
    }
}

impl eframe::App for App {
    fn update(&mut self, ctx: &egui::Context, _: &mut eframe::Frame) {
        let (page, progress) = {
            let s = self.shared.lock().unwrap();
            (s.page.clone(), s.progress)
        };
        egui::CentralPanel::default().frame(egui::Frame::default().fill(ctx.style().visuals.panel_fill).inner_margin(26.0)).show(ctx, |ui| {
            ui.horizontal(|ui| {
                ui.add(egui::Image::new(&self.picture).fit_to_exact_size(egui::vec2(150.0, 150.0)));
                ui.add_space(10.0);
                ui.vertical(|ui| {
                    ui.add_space(38.0);
                    ui.label(RichText::new(NAME).size(34.0).color(GOLD));
                    ui.label(RichText::new("Victoria II with a new engine, mods and multiplayer").color(DIM));
                });
            });
            ui.add_space(14.0);
            ui.separator();
            ui.add_space(8.0);
            let big = |text: &str| egui::Button::new(RichText::new(text).size(22.0)).min_size(egui::vec2(220.0, 50.0));
            match page {
                Page::Welcome => {
                    match &self.folder {
                        Some(folder) => {
                            ui.label("Your Victoria II was found here:");
                            ui.label(RichText::new(folder.display().to_string()).color(GOLD));
                        }
                        None => {
                            ui.label("Victoria II was not found on this computer.");
                            ui.label(RichText::new("It has to be installed first (Steam or GOG). If it is, show me where:").color(DIM));
                        }
                    }
                    if self.picked_wrong {
                        ui.label(RichText::new("That is not the Victoria 2 folder: there is no v2game.exe in it.").color(Color32::from_rgb(0xff, 0x9a, 0x80)));
                    }
                    if self.folder.is_some() {
                        if ui.link(RichText::new("Use another folder").color(DIM)).clicked() {
                            self.pick();
                        }
                        ui.checkbox(&mut self.desktop, "Put an icon on the desktop");
                        ui.add_space(8.0);
                        ui.horizontal(|ui| {
                            if ui.add(big("Install")).clicked() {
                                self.work(ctx, false);
                            }
                            ui.label(RichText::new("The original game stays as it is.").color(DIM));
                        });
                    } else if ui.add(big("Choose the folder")).clicked() {
                        self.pick();
                    }
                }
                Page::Working => {
                    ui.label("One moment...");
                    ui.add(egui::ProgressBar::new(progress).desired_height(22.0).fill(GOLD));
                }
                Page::Done => {
                    ui.label(RichText::new("Done. Have fun!").size(24.0));
                    ui.label(RichText::new("Start it with the icon on the desktop or in the start menu. The very first start prepares the game for about a minute.").color(DIM));
                    ui.add_space(8.0);
                    ui.horizontal(|ui| {
                        if ui.add(big("Play")).clicked() {
                            if let Some(folder) = &self.folder {
                                install::start(folder);
                            }
                            ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                        }
                        if ui.add(big("Close")).clicked() {
                            ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                        }
                    });
                }
                Page::AskRemove => {
                    ui.label(format!("Remove {NAME}?"));
                    ui.label(RichText::new("The original Victoria II, your mods and your saved games stay.").color(DIM));
                    ui.add_space(8.0);
                    ui.horizontal(|ui| {
                        if ui.add(big("Remove")).clicked() {
                            self.work(ctx, true);
                        }
                        if ui.add(big("Keep")).clicked() {
                            ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                        }
                    });
                }
                Page::Removed => {
                    ui.label(RichText::new("It has been removed.").size(24.0));
                    if ui.add(big("Close")).clicked() {
                        ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                    }
                }
                Page::Failed(text) => {
                    ui.label(RichText::new("That did not work.").size(24.0));
                    ui.label(RichText::new(text).color(Color32::from_rgb(0xff, 0x9a, 0x80)));
                    if ui.add(big("Try again")).clicked() {
                        let removing = !install::has_payload();
                        self.shared.lock().unwrap().page = if removing { Page::AskRemove } else { Page::Welcome };
                    }
                }
            }
        });
    }
}

fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let folder_arg = args.get(1).map(PathBuf::from);
    match args.first().map(String::as_str) {
        Some("--pack") if args.len() == 3 => {
            if let Err(e) = install::pack(&PathBuf::from(&args[1]), &PathBuf::from(&args[2])) {
                eprintln!("{e}");
                std::process::exit(1);
            }
            return;
        }
        // without a window
        Some("--quiet") => {
            let folder = folder_arg.as_deref().and_then(find::game_in).or_else(find::game);
            let result = folder.ok_or("Victoria II was not found.".to_string()).and_then(|f| install::install(&f, !args.iter().any(|a| a == "--no-icon"), &|_| {}));
            std::process::exit(result.map_or_else(|e| { eprintln!("{e}"); 1 }, |_| 0));
        }
        Some("--quiet-remove") => {
            let folder = folder_arg.or_else(install::own_folder);
            std::process::exit(folder.map_or(1, |f| install::remove(&f).map_or(1, |_| 0)));
        }
        Some("--find") => {
            println!("{}", find::game().map_or("not found".into(), |f| f.display().to_string()));
            return;
        }
        _ => {}
    }
    let removing = !install::has_payload() || args.first().map_or(false, |a| a == "--remove");
    let folder = folder_arg.as_deref().and_then(find::game_in).or_else(|| if removing { install::own_folder() } else { find::game() });
    let page = if removing { Page::AskRemove } else { Page::Welcome };
    let icon = eframe::icon_data::from_png_bytes(include_bytes!("../picture.png")).expect("icon");
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_inner_size([680.0, 470.0]).with_resizable(false).with_maximize_button(false).with_icon(icon),
        centered: true,
        ..Default::default()
    };
    let title = format!("{NAME} Setup");
    let _ = eframe::run_native(&title, options, Box::new(move |cc| Ok(Box::new(App::new(cc, page, folder)))));
}
