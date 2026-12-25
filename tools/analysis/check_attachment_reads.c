#include <stdio.h>
#include "csf/panvk_vX_cmd_draw.c"

static struct panvk_cmd_buffer cmd;
static struct panvk_image images[2];
static struct panvk_image_view views[2];

enum attachment { ABSENT, OPTIMAL, GENERAL, UNBOUND, SPARSE };

static VkRenderingAttachmentInfo
attachment(unsigned i, enum attachment kind)
{
   struct panvk_image *image = &images[i];
   image->plane_count = 1;
   image->planes[0].plane.base = kind == UNBOUND ? 0 : 0x10000 * (i + 1);
   image->planes[0].plane.layout.data_size_B = 0x8000;
   image->sparse.device_address = kind == SPARSE ? 0x8000 : 0;
   views[i].vk.image = &image->vk;
   return (VkRenderingAttachmentInfo){
      .imageView = kind == ABSENT ? VK_NULL_HANDLE : (VkImageView)(uintptr_t)&views[i],
      .imageLayout = kind == OPTIMAL ? VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL,
   };
}

int
main(void)
{
   unsigned cases = 0;
   for (unsigned color = ABSENT; color <= SPARSE; color++) {
      for (unsigned depth = ABSENT; depth <= SPARSE; depth++) {
         VkRenderingAttachmentInfo c = attachment(0, color), d = attachment(1, depth);
         VkRenderingInfo info = {
            .colorAttachmentCount = 1, .pColorAttachments = &c, .pDepthAttachment = &d,
         };
         unsigned want = (color >= GENERAL ? 1 : 0) | (depth >= GENERAL ? 2 : 0);
         for (unsigned state = 0; state < 8; state++) {
            info.flags = state & 4 ? VK_RENDERING_RESUMING_BIT : 0;
            cmd.state.g2_self.read = state & 3;
            g2_self_begin(&cmd, &info);
            const __typeof__(cmd.state.g2_self) *self = &cmd.state.g2_self;
            if (self->want != want || self->read != (info.flags ? state & 3 : 0))
               return 1;
            for (unsigned i = 0; i < 2; i++) {
               const struct g2_ranges *r = &self->att[i];
               unsigned kind = i ? depth : color;
               if (g2_ranges_hit(r, 0x10000 * (i + 1), 0x10000 * (i + 1) + 1) != (kind >= GENERAL) ||
                   g2_ranges_hit(r, 1, 2) != (kind == UNBOUND || kind == SPARSE))
                  return 2;
            }
            if (want) {
               struct panvk_g2_mem_info m = {0};
               if (g2_track_image_hits2(NULL, NULL, self->att, self->want, NULL, &m) != want)
                  return 3;
               m.valid = true;
               if (g2_track_image_hits2(NULL, NULL, self->att, self->want, NULL, &m))
                  return 4;
               m.img_unknown = true;
               if (g2_track_image_hits2(NULL, NULL, self->att, self->want, NULL, &m) != want)
                  return 5;
            }
            cases++;
         }
      }
   }
   printf("attachment reads: %u cases passed\n", cases);
   return 0;
}
