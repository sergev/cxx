// Memory in whole pages.
export module sys:memory;

import core;
import :error;

export namespace sys {

// Sizes and addresses of mapped memory are multiples of this.
core::usize page_size();

// Gets memory filled with zeros. The size is rounded up to whole pages.
Result<void*> map_memory(core::usize size);
// Returns it, or a part of it that consists of whole pages.
void unmap_memory(void* start, core::usize size);

}  // namespace sys
