#pragma once

#include "MeshImportExportTool.h"

struct FIEPropertyObject
{
	std::string PropertyName;

	std::string TextureType;
	std::string TextureName;
	std::string TextureFilename;
};
//

DEFINE_PROPERTY_IE(int, 4);
DEFINE_PROPERTY_IE(int, 3);
DEFINE_PROPERTY_IE(int, 2);
DEFINE_PROPERTY_IE(int, 1);
DEFINE_PROPERTY_IE(char, 4);
DEFINE_PROPERTY_IE(char, 3);
DEFINE_PROPERTY_IE(char, 2);
DEFINE_PROPERTY_IE(char, 1);
DEFINE_PROPERTY_IE(float, 4);
DEFINE_PROPERTY_IE(float, 3);
DEFINE_PROPERTY_IE(float, 2);
DEFINE_PROPERTY_IE(float, 1);
DEFINE_PROPERTY_IE(double, 4);
DEFINE_PROPERTY_IE(double, 3);
DEFINE_PROPERTY_IE(double, 2);
DEFINE_PROPERTY_IE(double, 1);

