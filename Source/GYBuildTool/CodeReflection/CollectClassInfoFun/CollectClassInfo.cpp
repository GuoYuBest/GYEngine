#include "CollectClassInfo.h"

namespace CollectClassInfo
{
	const char SpaceString[] = " ";
	const char ColonString[] = ":";
	const char CommaString[] = ",";
	const char LeftParenthesisString[] = "(";
	const char StarString[] = "*";
	const char FetchAddressString[] = "&";
	const char CodeType[] = "CodeType";
	const char EqualSign[] = "=";
	const char Colon[] = "\"";

	void ProcessingReflexParameters(
		const string& InRowStrong,
		FBuildElement* InBuildElement)
	{
		char* Ptr = const_cast<char*>(InRowStrong.c_str());

		char R[1024] = { 0 };
		char L[1024] = { 0 };

		split(Ptr, LeftParenthesisString, L, R, false);

		trim_start_and_end_inline(R);

		remove_char_end(R, ')');

		// guoyu:先按逗号拆分标记参数，带等号的条目写入元数据，其余作为独立标记。
		vector<string> ElementStr;
		simple_cpp_string_algorithm::parse_into_vector_array(R, ElementStr, CommaString);

		for (auto& Tmp : ElementStr)
		{
			char* RowPtr = const_cast<char*>(Tmp.c_str());
			if (simple_cpp_string_algorithm::string_contain(Tmp, EqualSign))
			{
				char EqualR[1024] = { 0 };
				char EqualL[1024] = { 0 };

				split(RowPtr, EqualSign, EqualL, EqualR, false);

				trim_start_and_end_inline(EqualL);

				if (simple_cpp_string_algorithm::string_contain(EqualR, Colon))
				{
					remove_all_char_end(EqualR,'\"');
				}
				trim_start_and_end_inline(EqualR);
				InBuildElement->Metas[EqualL] = EqualR;
			}
			else //是字段
			{
				trim_start_and_end_inline(RowPtr);
				InBuildElement->Fields.push_back(RowPtr);
			}
		}
	}

	bool GetCodeTypeByFunc(
		const string& RowStrong, 
		FFunctionAnalysis& FunctionAnalysis)
	{
		char* Ptr = const_cast<char*>(RowStrong.c_str());

		char R[1024] = { 0 };
		char L[1024] = { 0 };

		split(Ptr, CodeType, R, L, false);

		vector<string> ElementStr;
		simple_cpp_string_algorithm::parse_into_vector_array(L, ElementStr, ",");

		if (simple_cpp_string_algorithm::string_contain(ElementStr[0],"Event"))
		{
			FunctionAnalysis.Metas["CodeType"] = "Event";

			return true;
		}
		else if (simple_cpp_string_algorithm::string_contain(ElementStr[0], "PureFunction"))
		{
			FunctionAnalysis.Metas["CodeType"] = "PureFunction";

			return true;
		}
		else if (simple_cpp_string_algorithm::string_contain(ElementStr[0], "Function"))
		{
			FunctionAnalysis.Metas["CodeType"] = "Function";

			return true;
		}
		
		return false;
	}

	FParamElement CollectionVariableType(
		std::string Variable,
		ECollectionParmType CollectionParmType = ECollectionParmType::Type_Parm)
	{
		char* Ptr = const_cast<char*>(Variable.c_str());

		FParamElement ParamElement;
		ParamElement.Name = "ReturnValue";

		if (simple_cpp_string_algorithm::string_contain(Variable, StarString))
		{
			remove_char_end(Ptr, '*');
			ParamElement.bPointer = true;
		}

		if (simple_cpp_string_algorithm::string_contain(Variable, FetchAddressString))
		{
			remove_char_end(Ptr, '&');
			ParamElement.bReference = true;
		}

		if (simple_cpp_string_algorithm::string_contain(Variable, "const"))
		{
			trim_start_and_end_inline(Ptr);

			remove_string_start(Ptr, "const");
			ParamElement.bConst = true;
		}

		trim_start_and_end_inline(Ptr);

		remove_char_start(const_cast<char*>(Variable.c_str()), '\t');
		ParamElement.Type = Variable;

		return ParamElement;
	}

	bool GetCodeTypeByProp(
		const string& RowStrong,
		FVariableAnalysis* VariableAnalysis)
	{
	
		char R[1024] = { 0 };
		char L[1024] = { 0 };

		char* Ptr = const_cast<char*>(RowStrong.c_str());
		split(Ptr, CodeType, R, L, false);

		vector<string> ElementStr;
		simple_cpp_string_algorithm::parse_into_vector_array(L, ElementStr, CommaString);
	
		if (simple_cpp_string_algorithm::string_contain(ElementStr[0], "Resources"))
		{
			VariableAnalysis->CodeType = "Resources";
			return true;
		}

		return false;
	}

	void AnalyticParameters(char* LStr, std::vector<FParamElement>& OutParam)
	{
		//解析参数和参数名
		vector<string> ElementStr;
		simple_cpp_string_algorithm::parse_into_vector_array(LStr, ElementStr, CommaString);

		//收集变量
		for (std::string& Ele : ElementStr)
		{
			char* ElePtr = const_cast<char*>(Ele.c_str());

			if (Ele == "")
			{
				continue;
			}

			//移除前后空格
			trim_start_and_end_inline(ElePtr);

			OutParam.push_back(FParamElement());
			FParamElement &ParamElement = OutParam[OutParam.size() - 1];

			char R[1024] = { 0 };
			char L[1024] = { 0 };
			if (simple_cpp_string_algorithm::string_contain(Ele, StarString))
			{
				ParamElement.bPointer = true;
				split(ElePtr, StarString, R, L, false);
			}
			else if (simple_cpp_string_algorithm::string_contain(Ele, FetchAddressString))
			{
				ParamElement.bReference = true;
				split(ElePtr, FetchAddressString, R, L, false);
			}
			else
			{
				split(ElePtr, SpaceString, R, L, false);
				if (R[0] == '\0')
				{
					strcpy(R, ElePtr);
				}
			}

			if (c_str_contain(R, "const"))
			{
				ParamElement.bConst = true;

				remove_string_start(R, "const");
			}

			//有可能是默认参数
			if (c_str_contain(L, EqualSign))
			{
				char R1[1024] = { 0 };
				char L1[1024] = { 0 };
				split(L, EqualSign, L1, R1, false);

				trim_start_and_end_inline(L1);
				trim_start_and_end_inline(R1);

				ParamElement.Name = L1;
				ParamElement.DefaultValue = R1;
			}
			else
			{
				trim_start_and_end_inline(L);
				ParamElement.Name = L;
			}

			trim_start_and_end_inline(R);

			ParamElement.Type = R;
		}
	}

	bool Collection(const string& Paths, FClassAnalysis& ClassAnalysis)
	{
		std::vector<std::string> StringArray;
		simple_cpp_helper_file::load_file_to_strings(Paths, StringArray);

		//收集filname
		ClassAnalysis.Filename = Paths;

		//遍历每一行代码
		for (int i = 0; i < StringArray.size(); i++)
		{
			string& Row = StringArray[i];
			char* RowPtr = const_cast<char*>(Row.c_str());

			//包含
			auto Contain = [&](const char* InSubString)->bool
			{
				return simple_cpp_string_algorithm::string_contain(Row, InSubString);
			};

			if (Contain("CODEREFLECTION"))
			{
				ClassAnalysis.CodeLine = i + 1;
			}

			//获取类名和继承名
			if ((Contain("\tclass") || Contain("class")) &&
				Contain(":") &&
				(Contain("protected") || Contain("private") || Contain("public")))
			{
				remove_string_start(RowPtr, "class ");
				remove_string_start(RowPtr, "\tclass ");

				if (Contain("_API"))
				{
					trim_start_inline(RowPtr);

					char R[1024] = { 0 };
					char L[1024] = { 0 };

					split(RowPtr, SpaceString, L, R, false);

					//API名称
					ClassAnalysis.APIName = L;

					Row = R;
				}

				vector<string> ElementStr;
				simple_cpp_string_algorithm::parse_into_vector_array(RowPtr, ElementStr, ColonString);
			
				//如果前后有空格 就把它修剪了
				trim_start_and_end_inline(const_cast<char*>(ElementStr[0].c_str()));
			
				ClassAnalysis.ClassName = ElementStr[0];
				ClassAnalysis.CodeCPPName = ElementStr[0];
				//去除C和G前缀
				{
					char* ClearClassNamePtr = const_cast<char*>(ClassAnalysis.CodeCPPName.c_str());

					trim_start_and_end_inline(ClearClassNamePtr);

					remove_char_start(ClearClassNamePtr, 'C');
					remove_char_start(ClearClassNamePtr, 'G');
				}

				//考虑到多继承问题
				if (ElementStr.size() >= 2)
				{
					vector<std::string> InheritElement;

					simple_cpp_string_algorithm::parse_into_vector_array(
						ElementStr[1].c_str(), InheritElement, CommaString);

					for (auto& Tmp : InheritElement)
					{
						char* TmpPtr = const_cast<char*>(Tmp.c_str());
						trim_start_inline(TmpPtr);

						remove_string_start(TmpPtr, "public");
						remove_string_start(TmpPtr, "protected");
						remove_string_start(TmpPtr, "private");

						trim_start_inline(TmpPtr);

						ClassAnalysis.InheritName.push_back(Tmp);
					}
				}
			}
		
			// guoyu:反射扫描按行识别标记，带标记的函数声明必须紧跟在标记下一行。
			if (Contain("CDIAPER"))
			{
				FFunctionAnalysis FunctionAnalysis;
				if (GetCodeTypeByFunc(Row, FunctionAnalysis))
				{
					ProcessingReflexParameters(Row,&FunctionAnalysis);

					Row = StringArray[i + 1];
					RowPtr = const_cast<char*>(Row.c_str());
				
					if (Contain("\tstatic") || Contain("static "))
					{
						FunctionAnalysis.bStatic = true;

						char R[1024] = { 0 };
						char L[1024] = { 0 };
						split(RowPtr, SpaceString, R, L, false);

						Row = L;
					}
					else if (Contain("virtual "))
					{
						FunctionAnalysis.bVirtual = true;

						char R[1024] = { 0 };
						char L[1024] = { 0 };

						split(RowPtr, SpaceString, R, L, false);

						Row = L;
					}

					//确定我们函数的返回类型
					char Tmp[1024] = { 0 };
					{
					
						char R[1024] = { 0 };
						trim_start_inline(RowPtr);

						split(RowPtr, SpaceString, R, Tmp, false);

						FunctionAnalysis.Return = CollectionVariableType(R, ECollectionParmType::Type_Return);
						
						{
							trim_end_inline(Tmp);

							char RStr[1024] = { 0 };
							char LStr[1024] = { 0 };

							split(Tmp, ")", RStr, LStr, false);

							memset(Tmp, 0, 1024);
							strcpy(Tmp, RStr);

						}

						char RStr[1024] = { 0 };
						char LStr[1024] = { 0 };

						split(Tmp, LeftParenthesisString, RStr, LStr, false);

						//函数名
						FunctionAnalysis.Name = RStr;

						AnalyticParameters(LStr,FunctionAnalysis.ParamArray);

						ClassAnalysis.Function.push_back(FunctionAnalysis);
					}
				}
			}	

			// guoyu:变量标记下一行提供类型和名称，标记行本身只提供反射元数据。
			if (Contain("CVARIABLE"))
			{
				if (Contain("CodeType"))
				{
					FVariableAnalysis VariableAnalysis;
					if (GetCodeTypeByProp(Row, &VariableAnalysis))
					{
						ProcessingReflexParameters(Row,&VariableAnalysis);

						char R[1024] = { 0 };
						char L[1024] = { 0 };

						Row = StringArray[i + 1];
						RowPtr = const_cast<char*>(Row.c_str());

						remove_char_start(RowPtr, '\t');
						remove_char_end(RowPtr, ';');

						if (Contain(StarString))
						{
							VariableAnalysis.bPointer = true;
							split(RowPtr, StarString, R, L, false);
						}

						if (Contain(FetchAddressString))
						{
							VariableAnalysis.bReference = true;
							split(RowPtr, FetchAddressString, R, L, false);
						}

						if (Contain(SpaceString))
						{
							split(RowPtr, SpaceString, R, L, false);
						}

						if (c_str_contain(R, "const"))
						{
							VariableAnalysis.bConst = true;
							remove_string_start(R, "const");
						}

						trim_start_and_end_inline(R);
						trim_start_and_end_inline(L);

						//是不是模板
						if (c_str_contain(R, "<") && c_str_contain(R, ">"))
						{
							char TempR[1024] = { 0 };
							char TempL[1024] = { 0 };
							split(R, "<", TempR, TempL, false);

							VariableAnalysis.Type = TempR;

							remove_char_end(TempL, '>');

							AnalyticParameters(TempL, VariableAnalysis.InternalType);
						}
						else
						{
							VariableAnalysis.Type = R;
						}
	
						VariableAnalysis.Name = L;

						ClassAnalysis.Variable.push_back(VariableAnalysis);
					}
				}
			}
		}

		return true;
	}
}