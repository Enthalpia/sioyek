#include <mupdf/fitz.h>
#include <stdio.h>
#include <string.h>

/* Verify content coverage rather than guessing transparency from RGB. */
int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    fz_context *ctx = fz_new_context(NULL, NULL, FZ_STORE_UNLIMITED);
    if (!ctx) return 2;
    fz_register_document_handlers(ctx);
    int failed = 0;
    fz_try(ctx) {
        for (int i = 1; i <= 2; ++i) {
            fz_document *doc = fz_open_document(ctx, argv[i]);
            fz_page *page = fz_load_page(ctx, doc, 0);
            fz_pixmap *full = fz_new_pixmap_from_page_contents(ctx, page, fz_identity, fz_device_rgb(ctx), 1);
            fz_irect bbox = fz_pixmap_bbox(ctx, full);
            fz_pixmap *slice = fz_new_pixmap_with_bbox(ctx, fz_device_rgb(ctx), bbox, NULL, 1);
            fz_clear_pixmap(ctx, slice);
            fz_device *dev = fz_new_draw_device(ctx, fz_identity, slice);
            fz_run_page_contents(ctx, page, dev, fz_identity, NULL);
            fz_close_device(ctx, dev);
            fz_drop_device(ctx, dev);
            long transparent = 0, opaque = 0, white = 0, edge = 0;
            for (int y = 0; y < full->h; ++y) {
                unsigned char *p = full->samples + y * full->stride;
                unsigned char *q = slice->samples + y * slice->stride;
                if (memcmp(p, q, full->w * 4)) failed = 1;
                for (int x = 0; x < full->w; ++x, p += 4) {
                    if (p[3] == 0) ++transparent;
                    else if (p[3] == 255) {
                        ++opaque;
                        if (p[0] == 255 && p[1] == 255 && p[2] == 255) ++white;
                    } else ++edge;
                }
            }
            printf("%s: transparent=%ld opaque=%ld white=%ld antialiased=%ld\n", argv[i], transparent, opaque, white, edge);
            if (i == 1 && (!transparent || !opaque || !white || !edge)) failed = 1;
            if (i == 2 && (transparent || edge || !opaque)) failed = 1;
            fz_drop_pixmap(ctx, slice);
            fz_drop_pixmap(ctx, full);
            fz_drop_page(ctx, page);
            fz_drop_document(ctx, doc);
        }
    }
    fz_catch(ctx) {
        fprintf(stderr, "%s\n", fz_caught_message(ctx));
        failed = 1;
    }
    fz_drop_context(ctx);
    return failed;
}
