**Build: link-time optimization** — release firmware now uses GCC LTO,
  reducing flash usage from 99.78% to 93.42%. Heap wrappers are explicitly
  preserved so malloc/free/calloc/realloc redirection remains intact.
