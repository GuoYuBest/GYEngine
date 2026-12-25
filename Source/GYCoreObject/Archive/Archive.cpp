#include "Archive.h"

void FArchive::Setp(int InSize)
{
	if (InSize < 0)
	{
		throw std::runtime_error("Invalid archive offset.");
	}
	RequireReadable(static_cast<size_t>(InSize));
	Pos += static_cast<size_t>(InSize);
}
