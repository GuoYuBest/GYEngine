#include "CompilerBytecodeBackend.h"
#include "../Core/BlueprintNode/BlueprintNode.h"
#include "../Core/BlueprintNode/BlueprintPin.h"
#include "CoreObject/FunctionObject.h"
#include "CoreObject/PropertyObject.h"
#include "BlueprintCompiledStatement.h"
#include "Terminal.h"
#include "ScriptBuilder.h"

FCompilerBytecodeBackend::FCompilerBytecodeBackend(FBlueprintFunctionContext& InContext)
	:Context(InContext)
{
}

void FCompilerBytecodeBackend::GenerateBytecode()
{
	// guoyu:入口函数保存整段字节码，后续调用按线性执行列表依次写入。
	FScriptBuilder Builder(Context.LinearExecutionList[0]->GetFunction()->Script);

	for (auto& Key : Context.LinearExecutionList)
	{
		auto& Tmp = Context.ListStatement[Key];
		shared_ptr<FBlueprintNode> Node = Key;

		if (Node->GetFunction())
		{	
			for (EBlueprintStatementType& InStatement : *Tmp)
			{
				switch (InStatement)
				{
					case BS_CallFunc:
					{
						Builder.Writer << EScriptCommand::Script_Funtion;
						Builder.Writer << Node->GetFunction();
						Builder.Writer << Node->GetGuid();
						break;
					}
					case BS_Nest:
					{
						if (Node->GetType() != EBlueprintNodeType::Event_BlueprintNode)//排除Event Node
						{
							CPropertyObject* StartProperty = Node->GetFunction()->GetNativeClass().Property;
							// guoyu:实参按反射属性链顺序写入，返回值属性不参与实参编码。
							while (StartProperty)
							{
								if (StartProperty->GetPropertyType() != EPropertyType::RETURN_PROPERTY)
								{
									FFunctionTerminal Terminal;
									if (Context.FindTerminal(Node->GetGuid(), StartProperty, Terminal))
									{
										Builder.SerializeTerminal(StartProperty, Terminal);
									}
								}

								StartProperty = dynamic_cast<CPropertyObject*>(StartProperty->Nest);
							}
						}

						// guoyu:按当前节点在线性列表中的位置寻找下一次调用。
						int Index = 0;
						for (int i = 0; i < Context.LinearExecutionList.size(); i++)
						{
							if (Node == Context.LinearExecutionList[i])
							{
								Index = i;
								break;
							}
						}

						Index++;
						if (Index < Context.LinearExecutionList.size())
						{
							auto NextNode = Context.LinearExecutionList[Index];
							Builder.Writer << EScriptCommand::Script_NestFunction;
							Builder.Writer << NextNode->GetFunction();
							Builder.Writer << NextNode->GetGuid();
						}

						break;
					}
					case BS_Return:
					{
						break;
					}
				}
			}
		}
	}
}
