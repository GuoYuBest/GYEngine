#pragma once
//Copyright (C) RenZhai.2019.All Rights Reserved.
//作者 人宅
//该c库的详细源码讲解在AboutCG 《手把手入门硬核c语言》视频工程里面：
//https://www.aboutcg.org/courseDetails/902/introduce
//希望学习其他方面技术 比如做UE4游戏, 可以访问下列网址：
//https://zhuanlan.zhihu.com/p/60117613
//
//bibi可以看到各个人宅系列教程介绍：
//https://space.bilibili.com/29544409
//
//个人博客网站
//http://renzhai.net
//
//关于本套案例的详细操作 :
//文字版本(详细)：
//https://zhuanlan.zhihu.com/p/144558934
//视频版本：
//https://www.bilibili.com/video/BV1x5411s7s3
#include "simple_library/public/simple_core_minimal/simple_c_core/simple_core_minimal.h"

//运行批处理 以管理员启动
//下面是案例

_CRT_BEGIN_C_HEADER
typedef struct
{
	char name[MAX_PATH];
	DWORD type;
	char buf[1024];
}freg_value;

typedef struct
{
	HKEY hkey;
	char filename[MAX_PATH];

	int size_value;
	freg_value value[1024];
}freg_info;

void init_feg_info(freg_info *info);

//注册 键信息
bool register_info(const freg_info *info);

//子项不运行存在子项 否则删除失败
bool delete_register_info(HKEY hkey, const char *filename);

//子项不运行存在子项 否则删除失败
bool delete_reg_key(HKEY hkey, const char *filename, const char *subkey_name);
_CRT_END_C_HEADER