/* xalpha <display>: every mapped window of an X server, its depth and opacity, and how much of it is transparent.
 * Prints counts only, never the picture. For overlays that turn black over a game: a see-through window has a=0 pixels. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xcb/xcb.h>
static xcb_connection_t *c;
static uint32_t prop(xcb_window_t w, const char *name, int *has)
{
   xcb_intern_atom_reply_t *a = xcb_intern_atom_reply(c, xcb_intern_atom(c, 1, strlen(name), name), NULL);
   uint32_t v = 0; *has = 0;
   if (a && a->atom) {
      xcb_get_property_reply_t *p = xcb_get_property_reply(c, xcb_get_property(c, 0, w, a->atom, 0, 0, 1), NULL);
      if (p && xcb_get_property_value_length(p) >= 4) { memcpy(&v, xcb_get_property_value(p), 4); *has = 1; }
      free(p);
   }
   free(a);
   return v;
}
static void walk(xcb_window_t w, int level)
{
   xcb_get_window_attributes_reply_t *at = xcb_get_window_attributes_reply(c, xcb_get_window_attributes(c, w), NULL);
   xcb_get_geometry_reply_t *g = xcb_get_geometry_reply(c, xcb_get_geometry(c, w), NULL);
   if (at && g && level && at->map_state == XCB_MAP_STATE_VIEWABLE && g->width > 8) {
      static const char *names[] = {"_NET_WM_WINDOW_OPACITY", "STEAM_OVERLAY", "STEAM_NOTIFICATION",
                                    "GAMESCOPE_EXTERNAL_OVERLAY", "STEAM_GAME", "STEAM_BIGPICTURE"};
      printf("%*s0x%x %ux%u%+d%+d depth %u", level * 2, "", w, g->width, g->height, g->x, g->y, g->depth);
      for (unsigned i = 0; i < 6; i++) { int h; uint32_t v = prop(w, names[i], &h); if (h) printf(" %s=%x", names[i], v); }
      xcb_get_image_reply_t *im = xcb_get_image_reply(c, xcb_get_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, w, 0, 0,
                                                      g->width, g->height, ~0u), NULL);
      if (im && g->depth >= 24) {
         const uint32_t *p = (const uint32_t *)xcb_get_image_data(im); size_t n = xcb_get_image_data_length(im) / 4;
         size_t a0 = 0, a255 = 0, black = 0, zero = 0;
         for (size_t i = 0; i < n; i++) {
            uint32_t a = p[i] >> 24; a0 += a == 0; a255 += a == 255;
            black += p[i] == 0xff000000u; zero += p[i] == 0;
         }
         printf(" | a=0 %.1f%% a=255 %.1f%% opaque black %.1f%% all zero %.1f%%", 100. * a0 / n, 100. * a255 / n,
                100. * black / n, 100. * zero / n);
      } else if (!im) printf(" | no image");
      free(im); printf("\n");
   }
   xcb_query_tree_reply_t *t = xcb_query_tree_reply(c, xcb_query_tree(c, w), NULL);
   if (t && level < 3) for (int i = 0; i < xcb_query_tree_children_length(t); i++) walk(xcb_query_tree_children(t)[i], level + 1);
   free(t); free(at); free(g);
}
int main(int argc, char **argv)
{
   c = xcb_connect(argc > 1 ? argv[1] : NULL, NULL);
   if (xcb_connection_has_error(c)) { printf("no connection\n"); return 1; }
   walk(xcb_setup_roots_iterator(xcb_get_setup(c)).data->root, 0);
   xcb_disconnect(c);
}
