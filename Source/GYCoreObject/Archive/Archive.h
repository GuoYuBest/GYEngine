#pragma once 
#include "CoreObjectMinimal.h"
#include "../GYCoreObjectMacro.h"
#include "../CodeReflection/ScriptCommand.h"
#include "CoreObject/FunctionObject.h"

#include <cstring>
#include <stdexcept>

class GYCOREOBJECT_API FArchive
{
public:
	FArchive(vector<unsigned char>& InData)
		:ScriptBuffer(InData)
		,Pos(0)
	{}
	//写入
public:
	virtual FArchive& operator<<(const vector<string>& Value)
	{
		WriteArray(Value);

		return *this;
	}

	virtual FArchive& operator<<(const vector<unsigned char>& Value)
	{
		int Num = Value.size();
		*this << Num;

		Serialize((void*)Value.data(), Num * sizeof(unsigned char));

		return *this;
	}

	virtual FArchive& operator<<(unsigned char Value)
	{
		Serialize(&Value, sizeof(unsigned char));

		return *this;
	}

	virtual FArchive& operator<<(const string& Value)
	{
		Serialize((void*)Value.c_str(), strlen(Value.c_str()) + 1);

		return *this;
	}

	virtual FArchive& operator<<(EScriptCommand Value)
	{
		Serialize(&Value,1);

		return *this;
	}

	virtual FArchive& operator<<(EPropertyType Value)
	{
		Serialize(&Value, sizeof(EPropertyType));

		return *this;
	}

	virtual FArchive& operator<<(int Value)
	{
		Serialize(&Value,sizeof(int));

		return *this;
	}

	virtual FArchive& operator<<(float Value)
	{
		Serialize(&Value, sizeof(float));

		return *this;
	}

	virtual FArchive& operator<<(bool Value)
	{
		Serialize(&Value, sizeof(bool));

		return *this;
	}

	virtual FArchive& operator<<(const simple_c_guid& Value)
	{
		Serialize((void*)&Value, sizeof(simple_c_guid));

		return *this;
	}

	virtual FArchive& operator<<(CFunctionObject* Value)
	{
		*this << Value->GetName();
		*this << Value->GetOuter()->GetName();

		return *this;
	}

	//读取
public:
	virtual FArchive& operator>>(vector<string>& Value)
	{
		ReadArray(Value);

		return *this;
	}

	virtual FArchive& operator>>(vector<unsigned char>& Value)
	{
		int Num = 0;
		*this >> Num;

		if (Num < 0)
		{
			throw std::runtime_error("Invalid byte array length.");
		}
		const size_t ByteCount = static_cast<size_t>(Num);
		RequireReadable(ByteCount);
		Value.clear();
		if (ByteCount != 0)
		{
			const auto* Begin = ScriptBuffer.data() + Pos;
			Value.assign(Begin, Begin + ByteCount);
			Pos += ByteCount;
		}

		return *this;
	}

	virtual FArchive& operator>>(string& Value)
	{
		RequireReadable(1);
		const auto* Begin = reinterpret_cast<const char*>(ScriptBuffer.data() + Pos);
		const auto* End = static_cast<const char*>(std::memchr(Begin, '\0', GetRemainingSize()));
		if (!End)
		{
			throw std::runtime_error("Unterminated archive string.");
		}
		Value.assign(Begin, End);
		Pos += Value.size() + 1;

		return *this;
	}

	virtual FArchive& operator>>(int& Value)
	{
		Read(Value);

		return *this;
	}

	virtual FArchive& operator>>(float& Value)
	{
		Read(Value);

		return *this;
	}

	virtual FArchive& operator>>(bool& Value)
	{
		Read(Value);

		return *this;
	}

	virtual FArchive& operator>>(simple_c_guid& Value)
	{
		Read(Value);

		return *this;
	}

	virtual FArchive& operator>>(EPropertyType& Value)
	{
		Read(Value);

		return *this;
	}

	virtual FArchive& operator>>(EScriptCommand& Value)
	{
		Read(Value);

		return *this;
	}

	void Setp(int InSize);
	size_t GetRemainingSize() const { return ScriptBuffer.size() - Pos; }
public:
	template<class T>
	void Read(T& Value)
	{
		RequireReadable(sizeof(T));
		std::memcpy(&Value, ScriptBuffer.data() + Pos, sizeof(T));
		Pos += sizeof(T);
	}

	template<class T>
	void ReadArray(vector<T>& Value)
	{
		int Num = 0;
		*this >> Num;

		if (Num < 0 || static_cast<size_t>(Num) > GetRemainingSize())
		{
			throw std::runtime_error("Invalid archive array length.");
		}
		Value.resize(static_cast<size_t>(Num));
		for (auto& Element : Value)
		{
			*this >> Element;
		}
	}

	template<class T>
	void WriteArray(const vector<T>& Value)
	{
		int Num = Value.size();
		*this << Num;

		for (size_t i = 0; i < Num; i++)
		{
			*this << Value[i];
		}
	}
public:
	virtual void Serialize(void* Value, long long Length)
	{
		if (Length == 0)
		{
			return;
		}

		const size_t Start = ScriptBuffer.size();
		if (Length < 0 || static_cast<unsigned long long>(Length) > ScriptBuffer.max_size() - Start)
		{
			throw std::length_error("Invalid archive write length.");
		}
		const size_t ByteCount = static_cast<size_t>(Length);
		ScriptBuffer.resize(Start + ByteCount);
		std::memcpy(ScriptBuffer.data() + Start, Value, ByteCount);
	}
private:
	void RequireReadable(size_t ByteCount) const
	{
		if (ByteCount > GetRemainingSize())
		{
			throw std::runtime_error("Incomplete archive data.");
		}
	}

	vector<unsigned char>& ScriptBuffer;
	size_t Pos;
};