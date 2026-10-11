// Test-only entry point: reuse the real application and dispatch checks on its GUI thread.
#include "OpenWithApplication.h"
#include <QTimer>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QClipboard>
#include <functional>
#include <stdexcept>
#include <iostream>
#include <regex>

static void run_feature_checks();
static int feature_failures = 0;
class FeatureCheckApplication : public OpenWithApplication {
public:
    FeatureCheckApplication(int& argc, char** argv) : OpenWithApplication(argc, argv) {
        QTimer::singleShot(2500, this, run_feature_checks);
    }
};
#define OpenWithApplication FeatureCheckApplication
#define main sioyek_application_main
#include "../../pdf_viewer/main.cpp"
#undef main
#undef OpenWithApplication

static MainWidget* viewer;
extern float DEFAULT_VERTICAL_LINE_COLOR[4];
extern bool SHOULD_DRAW_UNRENDERED_PAGES;
extern float PAGE_SEPARATOR_WIDTH;
extern bool SLICED_RENDERING;
extern bool PRESERVE_IMAGE_COLORS;
extern bool INVERTED_PRESERVED_IMAGE_COLORS;
static QString artifact_dir;
static QJsonArray results;
static void delay(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
static void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
static void wait_for(std::function<bool()> predicate, const char* message, int timeout=30000) {
    QElapsedTimer timer; timer.start();
    while (!predicate() && timer.elapsed()<timeout) delay(100);
    require(predicate(), message);
}
static void check(const char* name, std::function<void()> action) {
    QString filter=qEnvironmentVariable("SIOYEK_CHECK_FILTER");
    if(!filter.isEmpty() && !QString::fromUtf8(name).contains(filter,Qt::CaseInsensitive)) return;
    QJsonObject result; result["name"]=name;
    try { action(); result["status"]="PASS"; std::cerr << "PASS " << name << std::endl; }
    catch (const std::exception& error) {
        result["status"]="FAIL"; result["reason"]=error.what(); ++feature_failures;
        std::cerr << "FAIL " << name << ": " << error.what() << std::endl;
        viewer->pop_current_widget(true); viewer->hide_command_line_edit();
    }
    results.append(result);
}
static void save_json(QString name, QJsonDocument data) {
    QFile file(artifact_dir+"/"+name); require(file.open(QIODevice::WriteOnly), "Cannot save report");
    file.write(data.toJson());
}
static void cmd(QString text) { viewer->execute_macro_sync(text); delay(150); }
static void go(int page) {
    viewer->opengl_widget->set_overview_page({});
    viewer->goto_page_with_page_number(page); viewer->main_document_view->fit_to_page_height();
    viewer->invalidate_render(); delay(200);
}
static QImage capture(QString name, PdfViewOpenGLWidget* widget=nullptr) {
    if (!widget) widget=viewer->opengl_widget;
    viewer->invalidate_render(); delay(350);
    wait_for([] { return !viewer->pdf_renderer->is_busy(); }, "Renderer never became idle");
    delay(200);
    QImage raw=widget->grabFramebuffer();
    if(TRANSPARENT_PAGES) {
        QImage premultiplied=raw.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
        long invalid=0;
        for(int y=0;y<premultiplied.height();++y) {
            const unsigned char* pixel=premultiplied.constScanLine(y);
            for(int x=0;x<premultiplied.width();++x,pixel+=4)
                if(pixel[0]>pixel[3]+1 || pixel[1]>pixel[3]+1 || pixel[2]>pixel[3]+1) ++invalid;
        }
        std::cerr<<"ALPHA "<<name.toStdString()<<" format="<<raw.format()<<" invalid-premultiplied="<<invalid<<std::endl;
        require(invalid==0,"Overlay produced invalid premultiplied pixels");
    }
    QImage image=raw.convertToFormat(QImage::Format_RGBA8888);
    require(!image.isNull(), "Empty framebuffer");
    require(image.save(artifact_dir+"/"+name+".png"), "Cannot save framebuffer");
    return image;
}
static long transparent_pixels(const QImage& im) {
    long count=0; for (int y=0;y<im.height();++y) for(int x=0;x<im.width();++x) if(im.pixelColor(x,y).alpha()==0) ++count;
    return count;
}
static QJsonObject annotations_with_actual_marks() {
    auto annotations=viewer->get_json_annotations();
    // Existing get_marks_json() mistakenly exports portals; verify real marks via DB.
    std::vector<Mark> marks; viewer->db_manager->select_mark(viewer->doc()->get_checksum(),marks);
    QJsonArray values; for(auto mark:marks) if(mark.symbol=='a' || mark.symbol=='A') values.append(mark.to_json(viewer->doc()->get_checksum()));
    annotations["marks"]=values;
    return annotations;
}
static void compare_annotation_ids(QJsonObject before, QJsonObject after) {
    for (const QString type : {QString("bookmarks"),QString("highlights"),QString("portals"),QString("marks")}) {
        for (auto item : before[type].toArray()) {
            QJsonObject expected=item.toObject(); bool found=false;
            for (auto candidate : after[type].toArray()) {
                auto actual=candidate.toObject();
                if(actual["uuid"]!=expected["uuid"]) continue;
                bool equal=true;
                for(auto it=expected.begin();it!=expected.end();++it) {
                    // Existing loaders serialize UTC timestamp strings without the original
                    // local time zone. Navigation/annotation persistence is checked separately.
                    if(it.key()=="creation_time" || it.key()=="modification_time") continue;
                    // Existing DB SQL serialization rounds floating-point coordinates.
                    if(it.value().isDouble() && actual[it.key()].isDouble()) {
                        if(std::abs(it.value().toDouble()-actual[it.key()].toDouble())>0.05) equal=false;
                    } else if(it.value()!=actual[it.key()]) equal=false;
                }
                if(equal) found=true;
            }
            require(found, ("Saved "+type+" changed or disappeared").toStdString().c_str());
        }
    }
}
static void run_feature_checks() {
    try {
        require(!windows.empty(), "Application has no main window"); viewer=windows.front();
        artifact_dir=QCoreApplication::applicationDirPath()+"/artifacts"; QDir().mkpath(artifact_dir);
        wait_for([] { return viewer->doc() && viewer->is_index_ready(); }, "Document indexing did not finish",60000);
        QString paper=QString::fromStdWString(viewer->doc()->get_path());
        if(qEnvironmentVariable("SIOYEK_FEATURE_PHASE")=="queued-shutdown") {
            check("shutdown with queued work after cache invalidation", [] {
                viewer->pdf_renderer->clear_cache();
                require(!viewer->opengl_widget->grabFramebuffer().isNull(),"No framebuffer during queued shutdown");
                // Deliberately quit without waiting for the new render requests.
                // The launcher checks that every worker and process exits.
            });
        } else if(qEnvironmentVariable("SIOYEK_FEATURE_PHASE")=="startup-only") {
            check("actual startup transparency mode", [] {
                require(TRANSPARENT_PAGES==(qEnvironmentVariable("SIOYEK_EXPECT_TRANSPARENT")=="1"),"Startup selected the wrong alpha mode");
                go(0); capture("startup-mode");
            });
        } else if(qEnvironmentVariable("SIOYEK_FEATURE_PHASE")=="render-regressions") {
            check("startup transparency option honors parser boundaries", [] {
                auto parser=get_command_line_parser();
                require(parser->parse({"sioyek","--","--transparent-pages"}),"Cannot parse option-like filename");
                require(!parser->isSet("transparent-pages"),"Filename treated as transparency option");
                require(parser->parse({"sioyek","--execute-command-data","--transparent-pages"}),"Cannot parse option-like data");
                require(!parser->isSet("transparent-pages"),"Command data treated as transparency option");
                require(parser->parse({"sioyek","--transparent-pages"}),"Cannot parse transparency option");
                require(parser->isSet("transparent-pages"),"Transparency option missing");
                delete parser;
                if(!TRANSPARENT_PAGES)
                    require(handle_args({"sioyek","--transparent-pages"})==nullptr,"Opaque instance accepted a transparency mode switch");
            });
            check("Fastread alpha in all palettes", [] {
                go(0);
                for (QString palette : {QString("normal"),QString("dark"),QString("custom")}) {
                    if(palette=="dark") cmd("toggle_dark_mode");
                    if(palette=="custom") { cmd("toggle_dark_mode"); cmd("toggle_custom_color"); }
                    QImage before=capture("fastread-"+palette+"-before");
                    if(TRANSPARENT_PAGES) require(before.pixelColor(0,0).alpha()==0,"Fixture corner is not transparent");
                    cmd("toggle_fastread");
                    QImage overlay=capture("fastread-"+palette+"-on");
                    if(TRANSPARENT_PAGES) {
                        require(std::abs(overlay.pixelColor(0,0).alpha()-128)<=1,"Fastread does not write source-over alpha");
                    }
                    cmd("toggle_fastread");
                    QImage after=capture("fastread-"+palette+"-off");
                    require(before.pixelColor(0,0)==after.pixelColor(0,0),"Fastread toggle did not restore canvas");
                }
                cmd("toggle_custom_color");
            });
            check("ruler over Fastread uses source-over alpha", [] {
                float saved=DEFAULT_VERTICAL_LINE_COLOR[3];
                DEFAULT_VERTICAL_LINE_COLOR[3]=0.5f;
                go(0); viewer->dv()->set_vertical_line_pos(viewer->dv()->get_offset_y());
                cmd("toggle_fastread");
                QImage image=capture("ruler-fastread-overlap");
                DEFAULT_VERTICAL_LINE_COLOR[3]=saved;
                viewer->dv()->exit_ruler_mode(); cmd("toggle_fastread");
                if(TRANSPARENT_PAGES)
                    require(std::abs(image.pixelColor(0,image.height()-10).alpha()-191)<=2,"Two 50% overlays do not produce 75% alpha");
            });
            check("moving freehand overlap uses source-over alpha", [] {
                ScratchPad pad;
                pad.on_view_size_change(viewer->opengl_widget->width(),viewer->opengl_widget->height());
                pad.on_compile();
                auto widget=viewer->opengl_widget;
                struct ResetScratchpad {
                    PdfViewOpenGLWidget* widget;
                    ~ResetScratchpad() { widget->moving_drawings.clear(); widget->set_scratchpad(nullptr); }
                } reset{widget};
                widget->set_scratchpad(&pad);
                FreehandDrawing dot; dot.type='r'; dot.alpha=0.5f;
                dot.points.push_back({{0,0},40});
                widget->moving_drawings={dot};
                QImage image=capture("freehand-moving-overlap");
                widget->moving_drawings.clear(); widget->set_scratchpad(nullptr);
                if(TRANSPARENT_PAGES)
                    require(std::abs(image.pixelColor(image.width()/2,image.height()/2).alpha()-191)<=2,"Moving stroke overlap has incorrect alpha");
            });
            check("compiled drawing dots render consistently", [] {
                ScratchPad pad;
                pad.on_view_size_change(viewer->opengl_widget->width(),viewer->opengl_widget->height());
                auto widget=viewer->opengl_widget;
                struct ResetScratchpad {
                    PdfViewOpenGLWidget* widget;
                    ~ResetScratchpad() { widget->set_scratchpad(nullptr); }
                } reset{widget};
                FreehandDrawing dot; dot.type='r'; dot.points.push_back({{0,0},40});
                pad.add_drawing(dot); widget->set_scratchpad(&pad);
                QImage first=capture("compiled-dot-first");
                require(pad.cached_compiled_drawing_data.has_value(),"Drawing was not compiled");
                QImage second=capture("compiled-dot-repeat");
                require(first==second,"Compiled dot changes across repeated frames");
                if(TRANSPARENT_PAGES) {
                    require(first.pixelColor(first.width()/2,first.height()/2).alpha()==255,"Compiled dot interior is not opaque");
                    require(first.pixelColor(0,0).alpha()==0,"Compiled dot made the canvas opaque");
                }
            });
            check("empty document keeps transparent canvas", [paper] {
                viewer->dv()->set_null_document();
                QImage image=capture("empty-document");
                viewer->open_document(paper.toStdWString()); delay(300); go(0);
                require(image.pixelColor(0,0).alpha()==(TRANSPARENT_PAGES ? 0 : 255),"Empty document has incorrect canvas alpha");
            });
            check("loading placeholders do not cover transparent paper", [] {
                go(0); capture("loading-before");
                bool saved=SHOULD_DRAW_UNRENDERED_PAGES;
                SHOULD_DRAW_UNRENDERED_PAGES=true;
                // A new zoom requests a missing texture without invoking the
                // unrelated global cache/document invalidation lifecycle.
                viewer->dv()->set_zoom_level(viewer->dv()->get_zoom_level()*1.013f,false);
                QImage image=viewer->opengl_widget->grabFramebuffer();
                SHOULD_DRAW_UNRENDERED_PAGES=saved;
                capture("loading-after");
                if(TRANSPARENT_PAGES)
                    require(image.pixelColor(image.width()/2,image.height()/2).alpha()==0,"Loading placeholder covered blank paper");
            });
            check("page separators keep the transparent canvas clear", [] {
                go(0);
                float saved=PAGE_SEPARATOR_WIDTH;
                PAGE_SEPARATOR_WIDTH=0;
                QImage before=capture("separator-disabled");
                PAGE_SEPARATOR_WIDTH=8;
                QImage after=capture("separator-enabled");
                PAGE_SEPARATOR_WIDTH=saved;
                if(TRANSPARENT_PAGES) require(before==after,"Page separator changed transparent output");
            });
            check("screenshots initialize alpha and flatten JPEG", [] {
                go(0); capture("screenshot-baseline");
                QString first=artifact_dir+"/window-first.png", second=artifact_dir+"/window-second.png";
                viewer->screenshot(first.toStdWString()); viewer->screenshot(second.toStdWString());
                QImage a(first), b(second);
                require(!a.isNull() && a==b,"Whole-window screenshot is not deterministic");
                QPoint corner=viewer->opengl_widget->mapTo(viewer,QPoint(3,3));
                require(a.pixelColor(corner).alpha()==(TRANSPARENT_PAGES ? 0 : 255),"Whole-window screenshot lost canvas alpha");
                QString jpeg=artifact_dir+"/framebuffer.jpg";
                viewer->framebuffer_screenshot(jpeg.toStdWString());
                QImage jpg(jpeg); require(!jpg.isNull(),"JPEG screenshot not saved");
                if(TRANSPARENT_PAGES) {
                    QColor color=jpg.pixelColor(3,3);
                    require(color.red()>250 && color.green()>250 && color.blue()>250,"JPEG transparency was not flattened against white");
                }
                QString crop=artifact_dir+"/crop.png";
                viewer->framebuffer_screenshot_js(crop, QJsonObject{{"x0",0},{"y0",0},{"x1",20},{"y1",20}});
                QImage cropped(crop); require(!cropped.isNull(),"Cropped screenshot not saved");
                require(cropped.pixelColor(3,3).alpha()==(TRANSPARENT_PAGES ? 0 : 255),"Cropped screenshot lost canvas alpha");
            });
            check("translucent PDF layers across palettes and image preservation", [paper] {
                viewer->open_document((QCoreApplication::applicationDirPath()+"/layers.pdf").toStdWString());
                go(0);
                bool saved_preserve=PRESERVE_IMAGE_COLORS, saved_invert=INVERTED_PRESERVED_IMAGE_COLORS;
                for(QString palette : {QString("normal"),QString("dark"),QString("custom")}) {
                    if(palette=="dark") cmd("toggle_dark_mode");
                    if(palette=="custom") { cmd("toggle_dark_mode"); cmd("toggle_custom_color"); }
                    for(bool preserve : {false,true}) {
                        PRESERVE_IMAGE_COLORS=preserve;
                        QImage image=capture("layers-"+palette+(preserve ? "-preserved" : "-transformed"));
                        if(TRANSPARENT_PAGES) {
                            long half=0, overlap=0, white=0;
                            for(int y=0;y<image.height();++y) for(int x=0;x<image.width();++x) {
                                QColor c=image.pixelColor(x,y);
                                if(std::abs(c.alpha()-128)<=2) ++half;
                                if(std::abs(c.alpha()-191)<=2) ++overlap;
                                if(c.alpha()==255 && c.red()>250 && c.green()>250 && c.blue()>250) ++white;
                            }
                            require(half>100,"50% PDF objects lost their alpha");
                            require(overlap>100,"Overlapping PDF objects lost their 75% alpha");
                            if(palette=="normal") require(white>100,"Painted white PDF content became transparent");
                        } else require(transparent_pixels(image)==0,"Disabled mode unexpectedly has transparent pixels");
                    }
                }
                INVERTED_PRESERVED_IMAGE_COLORS=true;
                capture("layers-custom-inverted-preserved");
                PRESERVE_IMAGE_COLORS=saved_preserve; INVERTED_PRESERVED_IMAGE_COLORS=saved_invert;
                cmd("toggle_custom_color");
                viewer->open_document(paper.toStdWString()); go(0);
            });
            check("PDF layers survive slicing rotation and layout changes", [paper] {
                viewer->open_document((QCoreApplication::applicationDirPath()+"/layers.pdf").toStdWString()); go(0);
                bool saved_slices=SLICED_RENDERING;
                for(bool sliced : {false,true}) {
                    SLICED_RENDERING=sliced;
                    for(int rotation=0;rotation<4;++rotation) {
                        QImage image=capture(QString("layers-sliced-%1-rotation-%2").arg(sliced).arg(rotation));
                        if(TRANSPARENT_PAGES) require(transparent_pixels(image)>100,"Rotation/slicing lost transparent canvas");
                        cmd("rotate_clockwise");
                    }
                }
                SLICED_RENDERING=saved_slices;
                cmd("toggle_two_page_mode"); capture("layers-two-page"); cmd("toggle_two_page_mode");
                cmd("toggle_presentation_mode"); capture("layers-presentation"); cmd("toggle_presentation_mode");
                viewer->doc()->set_should_render_pdf_annotations(false); capture("layers-without-pdf-annotations");
                viewer->doc()->set_should_render_pdf_annotations(true); capture("layers-with-pdf-annotations");
                for(int i=0;i<3;++i) { cmd("zoom_in"); capture(QString("layers-zoom-%1").arg(i)); }
                viewer->open_document(paper.toStdWString()); go(0);
            });
        } else if(qEnvironmentVariable("SIOYEK_FEATURE_PHASE")=="fast-selection") {
            check("search selection before repaint", [] {
                go(0); viewer->perform_search(L"electron",false,false);
                wait_for([] { return viewer->is_search_ready(); },"Fast-selection search did not finish");
                int count=viewer->opengl_widget->get_num_search_results(); require(count>3,"Too few search matches");
                viewer->opengl_widget->set_search_result_offset(count-1);
                auto match=viewer->opengl_widget->get_current_search_result(); require(match.has_value(),"No lazy search result");
                require(match->rects.empty(),"Test did not select an unpainted search result");
                viewer->handle_select_current_search_match();
                require(!viewer->get_selected_text().empty(),"Early search selection failed");
                capture("fast-selection");
            });
        } else if(qEnvironmentVariable("SIOYEK_FEATURE_PHASE")=="reopen") {
            check("persistence after application restart", [] {
                QFile file(artifact_dir+"/saved-annotations.json"); require(file.open(QIODevice::ReadOnly),"Missing saved annotations");
                QJsonObject expected=QJsonDocument::fromJson(file.readAll()).object();
                save_json("reopened-annotations.json",QJsonDocument(annotations_with_actual_marks()));
                compare_annotation_ids(expected,annotations_with_actual_marks());
                require(viewer->doc()->get_highlights().size()>0,"No saved highlights");
                cmd("goto_mark(a)");
                auto mark=viewer->doc()->get_mark_if_exists('a'); require(mark.has_value(),"Saved mark missing");
                require(std::abs(viewer->dv()->get_offset_y()-mark->y_offset)<1,"Saved mark cannot be visited");
                capture("reopened-local-mark");
                cmd("goto_mark(A)");
                auto global=viewer->doc()->get_mark_if_exists('A'); require(global.has_value(),"Saved global mark missing");
                require(std::abs(viewer->dv()->get_offset_y()-global->y_offset)<1,"Saved global mark cannot be visited");
                auto bookmark=viewer->doc()->get_bookmarks().front();
                cmd("goto_bookmark"); viewer->handle_action_in_menu(L"select"); delay(200);
                require(std::abs(viewer->dv()->get_offset_y()-bookmark.get_y_offset())<1,"Saved bookmark cannot be visited");
                cmd("goto_highlight"); viewer->handle_action_in_menu(L"select"); delay(200);
                require(std::abs(viewer->dv()->get_offset_y()-viewer->doc()->get_highlights().front().selection_begin.y)<100,"Saved highlight cannot be visited");
                capture("reopened-highlight");
                auto portal=viewer->doc()->get_portals().front(); viewer->dv()->goto_portal(&portal); delay(200);
                require(std::abs(viewer->dv()->get_offset_y()-portal.dst.book_state.offset_y)<1,"Saved portal cannot be visited");
                capture("reopened-portal");
            });
        } else {
            check("research PDF and canvas", [] {
                require(viewer->doc()->num_pages()==20,"Unexpected research PDF page count"); go(0);
                auto image=capture("paper-normal");
                if(TRANSPARENT_PAGES) require(transparent_pixels(image)>1000,"No transparent canvas pixels");
                else require(transparent_pixels(image)==0,"Opaque baseline lost alpha");
            });
            check("search and next/previous navigation", [] {
                go(0); viewer->perform_search(L"entanglement",false,false);
                wait_for([] { return viewer->is_search_ready(); },"Search did not finish");
                require(viewer->opengl_widget->get_num_search_results()>10,"Too few search hits");
                std::cerr << "Search hits: " << viewer->opengl_widget->get_num_search_results() << std::endl;
                cmd("next_item");
                auto first=viewer->opengl_widget->get_current_search_result(); require(first.has_value(),"No current search match");
                int first_index=viewer->opengl_widget->get_current_search_result_index();
                cmd("next_item");
                require(viewer->opengl_widget->get_current_search_result_index()!=first_index,"Next search match did not advance");
                cmd("previous_item");
                require(viewer->opengl_widget->get_current_search_result_index()==first_index,"Previous search match did not restore index");
                capture("search-before-selection");
                require(!viewer->opengl_widget->get_current_search_result()->rects.empty(),"Search match rectangles not ready");
                cmd("select_current_search_match");
                require(viewer->get_selected_text().find(L"entanglement")!=std::wstring::npos,"Search match selection failed");
                capture("search-and-selection");
            });
            check("highlight creation, color modes and navigation", [] {
                auto count=viewer->doc()->get_highlights().size(); cmd("add_highlight(a)");
                require(viewer->doc()->get_highlights().size()==count+1,"Highlight was not saved");
                viewer->handle_stop_search(); viewer->opengl_widget->clear_all_selections();
                auto highlight=viewer->doc()->get_highlights().back();
                require(!highlight.highlight_rects.empty(),"Highlight has no drawing rectangles");
                capture("highlight-normal"); cmd("toggle_custom_color"); capture("highlight-custom");
                cmd("toggle_dark_mode"); capture("highlight-dark"); cmd("toggle_dark_mode");
                cmd("add_highlight(A)"); require(viewer->doc()->get_highlights().back().type=='A',"Underline type change failed"); capture("highlight-underline");
                cmd("add_highlight(_)"); require(viewer->doc()->get_highlights().back().type=='_',"Strike type change failed"); capture("highlight-strike");
                cmd("add_highlight(a)");
                go(19); cmd("goto_highlight"); require(!viewer->current_widget_stack.empty(),"Highlight menu did not open");
                viewer->handle_action_in_menu(L"select"); delay(200);
                require(std::abs(viewer->dv()->get_offset_y()-highlight.selection_begin.y)<100,"Highlight menu failed to navigate");
            });
            check("inverted text selection", [] {
                viewer->perform_search(L"entanglement",false,false);
                wait_for([] { return viewer->is_search_ready(); },"Selection search did not finish");
                cmd("next_item"); capture("inverted-selection-search"); cmd("select_current_search_match");
                require(!viewer->get_selected_text().empty(),"Selection is empty");
                cmd("setconfig_invert_selected_text(1)"); capture("inverted-selection");
                cmd("setconfig_invert_selected_text(0)"); viewer->clear_selected_text();
            });
            check("local and global marks", [] {
                go(2); float local=viewer->dv()->get_offset_y(); cmd("set_mark(a)");
                go(4); float global=viewer->dv()->get_offset_y(); cmd("set_mark(A)");
                go(0); cmd("goto_mark(a)"); require(std::abs(viewer->dv()->get_offset_y()-local)<1,"Local mark navigation failed");
                cmd("goto_mark(A)"); require(std::abs(viewer->dv()->get_offset_y()-global)<1,"Global mark navigation failed");
                capture("mark-navigation");
            });
            check("bookmark creation, list and navigation", [] {
                go(3); float target=viewer->dv()->get_offset_y(); auto count=viewer->doc()->get_bookmarks().size();
                cmd("add_bookmark(Transparency compatibility test)");
                require(viewer->doc()->get_bookmarks().size()==count+1,"Bookmark creation failed");
                go(0); cmd("goto_bookmark"); require(!viewer->current_widget_stack.empty(),"Bookmark menu did not open");
                viewer->screenshot((artifact_dir+"/bookmark-menu.png").toStdWString());
                viewer->handle_action_in_menu(L"select"); delay(200);
                require(std::abs(viewer->dv()->get_offset_y()-target)<1,"Bookmark menu failed to navigate");
            });
            check("portal creation and destination navigation", [] {
                go(5); float source=viewer->dv()->get_offset_y(); auto count=viewer->doc()->get_portals().size(); cmd("portal");
                go(8); float destination=viewer->dv()->get_offset_y(); cmd("portal");
                require(viewer->doc()->get_portals().size()==count+1,"Portal creation failed");
                auto portal=viewer->doc()->get_portals().back();
                require(std::abs(portal.src_offset_y-source)<1,"Portal source changed");
                require(std::abs(portal.dst.book_state.offset_y-destination)<1,"Portal destination changed");
                go(0); viewer->main_document_view->goto_portal(&portal); delay(200);
                require(std::abs(viewer->dv()->get_offset_y()-destination)<1,"Portal did not navigate to destination");
                go(5); cmd("show_portal_window"); delay(700);
                require(viewer->is_helper_visible(),"Portal helper did not open");
                require(viewer->helper_document_view()->get_document()!=nullptr,"Portal helper has no document");
                capture("portal-helper",viewer->helper_opengl_widget());
                cmd("toggle_dark_mode"); capture("portal-helper-dark",viewer->helper_opengl_widget());
                cmd("toggle_custom_color"); capture("portal-helper-custom",viewer->helper_opengl_widget()); cmd("toggle_custom_color");
                cmd("toggle_window_configuration"); require(!viewer->is_helper_visible(),"Helper did not hide");
                cmd("toggle_window_configuration"); require(viewer->is_helper_visible(),"Helper did not reopen");
            });
            check("portal helper alpha-capable native window", [] {
                if(TRANSPARENT_PAGES) require(viewer->helper_opengl_widget()->testAttribute(Qt::WA_TranslucentBackground),"Helper window has no translucent native background");
            });
            check("research-paper internal link and preview", [] {
                bool tested=false;
                for(int page=0;page<viewer->doc()->num_pages() && !tested;++page) {
                    go(page); std::vector<PdfLink> links; viewer->dv()->get_visible_links(links);
                    for(size_t i=0;i<links.size() && !tested;++i) {
                        if(fz_is_external_link(viewer->mupdf_context,links[i].uri.c_str())) continue;
                        auto target=parse_uri(viewer->mupdf_context,viewer->doc()->doc,links[i].uri);
                        if(target.page-1==page) continue;
                        viewer->set_highlight_links(true,true); capture("paper-link-labels");
                        viewer->handle_overview_link(std::to_wstring(i)); delay(200);
                        require(viewer->opengl_widget->get_overview_page().has_value(),"Paper link preview missing");
                        require(viewer->get_json_state()["overview"].toObject()["target_page"].toInt()==target.page-1,"Paper preview reached wrong page");
                        capture("paper-link-overview"); viewer->opengl_widget->set_overview_page({});
                        viewer->handle_open_link(std::to_wstring(i)); delay(200);
                        require(viewer->get_current_page_number()==target.page-1,"Paper internal link reached wrong page");
                        capture("paper-link-destination"); tested=true;
                        std::cerr<<"Paper link source page="<<page+1<<" target page="<<target.page<<std::endl;
                    }
                }
                require(tested,"No cross-page internal paper link could be tested");
            });
            // Paper links are enumerated; use a controlled unpainted PDF for deterministic internal-link targets.
            check("PDF links and overview preview", [paper] {
                int internal=0,external=0;
                for(int page=0;page<viewer->doc()->num_pages();++page)
                    for(fz_link* link=viewer->doc()->get_page_links(page);link;link=link->next)
                        if(fz_is_external_link(viewer->mupdf_context,link->uri)) ++external; else ++internal;
                std::cerr << "Research PDF links: internal="<<internal<<" external="<<external<<std::endl;
                QString nav=QCoreApplication::applicationDirPath()+"/navigation.pdf";
                viewer->open_document(nav.toStdWString()); delay(300); go(0);
                std::vector<PdfLink> links; viewer->dv()->get_visible_links(links);
                int internal_index=-1,external_index=-1;
                for(size_t i=0;i<links.size();++i)
                    if(fz_is_external_link(viewer->mupdf_context,links[i].uri.c_str())) external_index=i; else internal_index=i;
                require(internal_index>=0,"No visible internal fixture link");
                require(external_index>=0,"No visible external fixture link");
                viewer->handle_open_link(std::to_wstring(external_index),true);
                require(QApplication::clipboard()->text().contains("example.com"),"External URL copy failed");
                auto target=parse_uri(viewer->mupdf_context,viewer->doc()->doc,links[internal_index].uri);
                viewer->set_highlight_links(true,true); capture("link-labels");
                viewer->handle_overview_link(std::to_wstring(internal_index)); delay(300);
                require(viewer->opengl_widget->get_overview_page().has_value(),"Link overview did not open");
                capture("link-overview"); viewer->opengl_widget->set_overview_page({});
                viewer->handle_open_link(std::to_wstring(internal_index)); delay(200);
                require(viewer->get_current_page_number()==target.page-1,"Internal link reached wrong page");
                capture("link-destination"); viewer->open_document(paper.toStdWString()); delay(300);
            });
            viewer->open_document(paper.toStdWString()); delay(300);
            check("Smart Jump to figure/equation reference", [paper] {
                // Avoid external-paper actions: inspect only numeric figure/equation references first.
                bool jumped=false;
                for(int page=0;page<std::min(6,viewer->doc()->num_pages()) && !jumped;++page) {
                    std::vector<fz_stext_char*> chars; get_flat_chars_from_stext_page(viewer->doc()->get_stext_with_page_number(page),chars);
                    std::wstring text; for(auto c:chars) text.push_back(c->c);
                    std::wregex pattern(L"(?:Fig\\.?|Eq\\.?)[ \\t]*([0-9]+)|\\(([0-9]+)\\)");
                    for(auto match=std::wsregex_iterator(text.begin(),text.end(),pattern);match!=std::wsregex_iterator() && !jumped;++match) {
                        auto group=(*match)[1].matched ? (*match)[1] : (*match)[2];
                        int index=group.first-text.begin(); if(index<0 || index>=static_cast<int>(chars.size())) continue;
                        fz_rect rect=fz_rect_from_quad(chars[index]->quad);
                        DocumentPos source{page,(rect.x0+rect.x1)/2,(rect.y0+rect.y1)/2};
                        auto info=viewer->find_location_of_text_under_pointer(source);
                        if(info.reference_type==ReferenceType::None || info.targets.empty()) continue;
                        DocumentPos target=info.targets.front();
                        if(target.page==source.page && std::abs(target.y-source.y)<30) continue;
                        go(page); viewer->dv()->goto_offset_within_page(source.page,source.y); delay(200);
                        WindowPos pos=viewer->dv()->document_to_window_pos_in_pixels_uncentered(source);
                        viewer->smart_jump_under_pos(pos); delay(250);
                        float expected=target.to_absolute(viewer->doc()).y;
                        require(std::abs(viewer->dv()->get_offset_y()-expected)<2,"Smart Jump reached wrong reference target");
                        std::cerr<<"Smart Jump source page="<<page+1<<" target page="<<target.page+1<<" type="<<reference_type_string(info.reference_type)<<std::endl;
                        capture("smart-jump"); jumped=true;
                    }
                }
                require(jumped,"No testable Smart Jump reference found in the research paper");
            });
            viewer->open_document(paper.toStdWString()); delay(300);
            check("saved annotations recorded for restart", [] {
                auto annotations=annotations_with_actual_marks();
                require(!annotations["bookmarks"].toArray().isEmpty(),"No bookmark to persist");
                require(!annotations["highlights"].toArray().isEmpty(),"No highlight to persist");
                require(!annotations["portals"].toArray().isEmpty(),"No portal to persist");
                save_json("saved-annotations.json",QJsonDocument(annotations));
            });
        }
        QJsonObject report; report["transparent_pages"]=TRANSPARENT_PAGES; report["phase"]=qEnvironmentVariable("SIOYEK_FEATURE_PHASE","create");
        report["failures"]=feature_failures; report["checks"]=results;
        save_json(qEnvironmentVariable("SIOYEK_FEATURE_PHASE","create")+"-report.json",QJsonDocument(report));
    } catch(const std::exception& error) { ++feature_failures; std::cerr<<"FATAL "<<error.what()<<std::endl; }
    QCoreApplication::quit();
}
int main(int argc,char** argv) {
    int rc=sioyek_application_main(argc,argv);
    return feature_failures ? 1 : rc;
}
