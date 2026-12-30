//---------------------------------------------------------------------------
#include "Riff/Riff_Base.h"
#include "Riff/Riff_C2PA_Helpers.h"
#include "Riff/Riff_C2PA_Helpers_CA.h"

//---------------------------------------------------------------------------
#include "ThirdParty/json/json.h"
#include "c2pa.h"
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <set>

#if defined(_WIN32) || defined(WIN32)
    #undef __TEXT
    #include <windows.h>
#else
    #include <sys/wait.h>
    #include <unistd.h>
#endif

#include "ZenLib/Ztring.h"
#include "ZenLib/File.h"
#include "Common/Common_About.h"

using namespace ZenLib;
using namespace std;


struct C2PA_FileStreamContext
{
    FILE* F;
};

struct C2PA_MemoryStreamContext
{
    string  Data;
    size_t  Pos;
};

//***************************************************************************
// Library loading/unloading
//***************************************************************************

#if defined(C2PA_DYNAMIC_LOADING)
#if defined(_WIN32) || defined(WIN32)
    static HMODULE C2PA_Module=NULL;
    #if !defined(_UNICODE)
        #define C2PA_DLL_NAME "c2pa_c.dll"
    #else
        #define C2PA_DLL_NAME L"c2pa_c.dll"
    #endif
    #define C2PA_GETPROC(_Module, _Name) GetProcAddress(_Module, _Name)
#elif defined(__APPLE__) && defined(__MACH__)
    #include <dlfcn.h>
    static void* C2PA_Module=NULL;
    #define C2PA_DLL_NAME "libc2pa_c.dylib"
    #define C2PA_GETPROC(_Module, _Name) dlsym(_Module, _Name)
#else
    #include <dlfcn.h>
    static void* C2PA_Module=NULL;
    #define C2PA_DLL_NAME "libc2pa_c.so"
    #define C2PA_GETPROC(_Module, _Name) dlsym(_Module, _Name)
#endif

static decltype(&c2pa_free)                     p_c2pa_free=NULL;
static decltype(&c2pa_settings_new)             p_c2pa_settings_new=NULL;
static decltype(&c2pa_settings_update_from_string) p_c2pa_settings_update_from_string=NULL;
static decltype(&c2pa_context_builder_new)      p_c2pa_context_builder_new=NULL;
static decltype(&c2pa_context_builder_set_settings) p_c2pa_context_builder_set_settings=NULL;
static decltype(&c2pa_context_builder_set_signer) p_c2pa_context_builder_set_signer=NULL;
static decltype(&c2pa_context_builder_build)    p_c2pa_context_builder_build=NULL;
static decltype(&c2pa_reader_from_context)      p_c2pa_reader_from_context=NULL;
static decltype(&c2pa_create_stream)            p_c2pa_create_stream=NULL;
static decltype(&c2pa_release_stream)           p_c2pa_release_stream=NULL;
static decltype(&c2pa_reader_with_stream)       p_c2pa_reader_with_stream=NULL;
static decltype(&c2pa_reader_with_manifest_data_and_stream) p_c2pa_reader_with_manifest_data_and_stream=NULL;
static decltype(&c2pa_reader_detailed_json)     p_c2pa_reader_detailed_json=NULL;
static decltype(&c2pa_reader_crjson)            p_c2pa_reader_crjson=NULL;
static decltype(&c2pa_error)                    p_c2pa_error=NULL;
static decltype(&c2pa_builder_from_context)     p_c2pa_builder_from_context=NULL;
static decltype(&c2pa_builder_with_definition)  p_c2pa_builder_with_definition=NULL;
static decltype(&c2pa_signer_from_info)         p_c2pa_signer_from_info=NULL;
static decltype(&c2pa_signer_create)            p_c2pa_signer_create=NULL;
static decltype(&c2pa_identity_signer_create)   p_c2pa_identity_signer_create=NULL;
static decltype(&c2pa_builder_sign)             p_c2pa_builder_sign=NULL;
static decltype(&c2pa_builder_add_ingredient_from_stream) p_c2pa_builder_add_ingredient_from_stream=NULL;
static decltype(&c2pa_builder_add_resource) p_c2pa_builder_add_resource=NULL;
static decltype(&c2pa_builder_update_hash_from_stream) p_c2pa_builder_update_hash_from_stream=NULL;
static decltype(&c2pa_builder_sign_embeddable) p_c2pa_builder_sign_embeddable=NULL;

#define c2pa_free                               p_c2pa_free
#define c2pa_settings_new                       p_c2pa_settings_new
#define c2pa_settings_update_from_string        p_c2pa_settings_update_from_string
#define c2pa_context_builder_new                p_c2pa_context_builder_new
#define c2pa_context_builder_set_settings       p_c2pa_context_builder_set_settings
#define c2pa_context_builder_set_signer         p_c2pa_context_builder_set_signer
#define c2pa_context_builder_build              p_c2pa_context_builder_build
#define c2pa_reader_from_context                p_c2pa_reader_from_context
#define c2pa_create_stream                      p_c2pa_create_stream
#define c2pa_release_stream                     p_c2pa_release_stream
#define c2pa_reader_with_stream                 p_c2pa_reader_with_stream
#define c2pa_reader_with_manifest_data_and_stream p_c2pa_reader_with_manifest_data_and_stream
#define c2pa_reader_detailed_json               p_c2pa_reader_detailed_json
#define c2pa_reader_crjson                      p_c2pa_reader_crjson
#define c2pa_error                              p_c2pa_error
#define c2pa_builder_from_context               p_c2pa_builder_from_context
#define c2pa_builder_with_definition            p_c2pa_builder_with_definition
#define c2pa_signer_from_info                   p_c2pa_signer_from_info
#define c2pa_signer_create                      p_c2pa_signer_create
#define c2pa_identity_signer_create             p_c2pa_identity_signer_create
#define c2pa_builder_sign                       p_c2pa_builder_sign
#define c2pa_builder_add_ingredient_from_stream p_c2pa_builder_add_ingredient_from_stream
#define c2pa_builder_add_resource               p_c2pa_builder_add_resource
#define c2pa_builder_update_hash_from_stream    p_c2pa_builder_update_hash_from_stream
#define c2pa_builder_sign_embeddable            p_c2pa_builder_sign_embeddable

#define C2PA_SYM(_Name) \
    p_##_Name=reinterpret_cast<decltype(p_##_Name)>(C2PA_GETPROC(C2PA_Module, #_Name)); \
    if (!p_##_Name) \
        Error=true;

//---------------------------------------------------------------------------
bool C2PA_Load()
{
    if (C2PA_Module)
        return true;

#if defined(_WIN32) || defined(WIN32)
    C2PA_Module=LoadLibrary(C2PA_DLL_NAME);
#else
    C2PA_Module=dlopen(C2PA_DLL_NAME, RTLD_LAZY);
#if defined(__APPLE__) && defined(__MACH__)
    if (!C2PA_Module)
        C2PA_Module=dlopen("@rpath/" C2PA_DLL_NAME, RTLD_LAZY);
#endif // defined(__APPLE__) && defined(__MACH__)
    if (!C2PA_Module)
        C2PA_Module=dlopen("./" C2PA_DLL_NAME, RTLD_LAZY);
    if (!C2PA_Module)
        C2PA_Module=dlopen("/usr/local/lib/" C2PA_DLL_NAME, RTLD_LAZY);
    if (!C2PA_Module)
        C2PA_Module=dlopen("/usr/local/lib64/" C2PA_DLL_NAME, RTLD_LAZY);
    if (!C2PA_Module)
        C2PA_Module=dlopen("/usr/lib/" C2PA_DLL_NAME, RTLD_LAZY);
    if (!C2PA_Module)
        C2PA_Module=dlopen("/usr/lib64/" C2PA_DLL_NAME, RTLD_LAZY);
#endif // defined(_WIN32) || defined(WIN32)
    if (!C2PA_Module)
        return false;

    bool Error=false;
    C2PA_SYM(c2pa_free)
    C2PA_SYM(c2pa_settings_new)
    C2PA_SYM(c2pa_settings_update_from_string)
    C2PA_SYM(c2pa_context_builder_new)
    C2PA_SYM(c2pa_context_builder_set_settings)
    C2PA_SYM(c2pa_context_builder_set_signer)
    C2PA_SYM(c2pa_context_builder_build)
    C2PA_SYM(c2pa_reader_from_context)
    C2PA_SYM(c2pa_create_stream)
    C2PA_SYM(c2pa_release_stream)
    C2PA_SYM(c2pa_reader_with_stream)
    C2PA_SYM(c2pa_reader_with_manifest_data_and_stream)
    C2PA_SYM(c2pa_reader_detailed_json)
    C2PA_SYM(c2pa_reader_crjson)
    C2PA_SYM(c2pa_error)
    C2PA_SYM(c2pa_builder_from_context)
    C2PA_SYM(c2pa_builder_with_definition)
    C2PA_SYM(c2pa_signer_from_info)
    C2PA_SYM(c2pa_signer_create)
    C2PA_SYM(c2pa_identity_signer_create)
    C2PA_SYM(c2pa_builder_sign)
    C2PA_SYM(c2pa_builder_add_ingredient_from_stream)
    C2PA_SYM(c2pa_builder_add_resource)
    C2PA_SYM(c2pa_builder_update_hash_from_stream)
    C2PA_SYM(c2pa_builder_sign_embeddable)

    if (Error)
    {
        C2PA_Unload();
        return false;
    }

    return true;
}

//---------------------------------------------------------------------------
void C2PA_Unload()
{
    if (!C2PA_Module)
        return;

#if defined(_WIN32) || defined(WIN32)
    FreeLibrary(C2PA_Module);
#else
    dlclose(C2PA_Module);
#endif
    C2PA_Module=NULL;

    p_c2pa_free=NULL;
    p_c2pa_settings_new=NULL;
    p_c2pa_settings_update_from_string=NULL;
    p_c2pa_context_builder_new=NULL;
    p_c2pa_context_builder_set_settings=NULL;
    p_c2pa_context_builder_set_signer=NULL;
    p_c2pa_context_builder_build=NULL;
    p_c2pa_reader_from_context=NULL;
    p_c2pa_create_stream=NULL;
    p_c2pa_release_stream=NULL;
    p_c2pa_reader_with_stream=NULL;
    p_c2pa_reader_with_manifest_data_and_stream=NULL;
    p_c2pa_reader_detailed_json=NULL;
    p_c2pa_reader_crjson=NULL;
    p_c2pa_error=NULL;
    p_c2pa_builder_from_context=NULL;
    p_c2pa_builder_with_definition=NULL;
    p_c2pa_signer_from_info=NULL;
    p_c2pa_signer_create=NULL;
    p_c2pa_identity_signer_create=NULL;
    p_c2pa_builder_sign=NULL;
    p_c2pa_builder_add_ingredient_from_stream=NULL;
    p_c2pa_builder_add_resource=NULL;
    p_c2pa_builder_update_hash_from_stream=NULL;
    p_c2pa_builder_sign_embeddable=NULL;
}

//---------------------------------------------------------------------------
bool C2PA_Available()
{
    return C2PA_Module!=NULL;
}
#else //c2pa_c is linked directly; nothing to do
bool C2PA_Load()   { return true; }
void C2PA_Unload() {}
bool C2PA_Available() { return true; }
#endif // defined(ENABLE_C2PA)

//***************************************************************************
// Callbacks
//***************************************************************************

//---------------------------------------------------------------------------
static intptr_t C2PA_ReadCallback(StreamContext* Context, uint8_t* Data, intptr_t Len)
{
    if (!Context || !Data || Len < 0)
        return -1;

    C2PA_FileStreamContext* FileContext=reinterpret_cast<C2PA_FileStreamContext*>(Context);
    if (!FileContext->F)
        return -1;

    size_t ReadSize=fread(Data, 1, (size_t)Len, FileContext->F);
    if (ReadSize==0 && ferror(FileContext->F))
        return -1;

    return (intptr_t)ReadSize;
}

//---------------------------------------------------------------------------
static intptr_t C2PA_SeekCallback(StreamContext* Context, intptr_t Offset, C2paSeekMode Mode)
{
    if (!Context)
        return -1;

    C2PA_FileStreamContext* FileContext=reinterpret_cast<C2PA_FileStreamContext*>(Context);
    if (!FileContext->F)
        return -1;

#if defined(_WIN32)
    if (_fseeki64(FileContext->F, (__int64)Offset, Mode) != 0)
        return -1;

    __int64 Position = _ftelli64(FileContext->F);
    if (Position < 0)
        return -1;

    return (intptr_t)Position;
#else
    if (fseeko(FileContext->F, (off_t)Offset, Mode) != 0)
        return -1;

    off_t Position = ftello(FileContext->F);
    if (Position < 0)
        return -1;

    return (intptr_t)Position;
#endif
}

//---------------------------------------------------------------------------
static intptr_t C2PA_WriteCallback(StreamContext* Context, const uint8_t* Data, intptr_t Len)
{
    if (!Context || !Data || Len < 0)
        return -1;

    C2PA_FileStreamContext* FileContext=reinterpret_cast<C2PA_FileStreamContext*>(Context);
    if (!FileContext->F)
        return -1;

    size_t WriteSize=fwrite(Data, 1, (size_t)Len, FileContext->F);
    if (WriteSize<(size_t)Len)
        return -1;

    return (intptr_t)WriteSize;
}

//---------------------------------------------------------------------------
static intptr_t C2PA_FlushCallback(StreamContext* Context)
{
    if (!Context)
        return -1;

    C2PA_FileStreamContext* FileContext=reinterpret_cast<C2PA_FileStreamContext*>(Context);
    if (!FileContext->F || fflush(FileContext->F)!=0)
        return -1;

    return 0;
}

//---------------------------------------------------------------------------
static intptr_t C2PA_MemoryReadCallback(StreamContext* Context, uint8_t* Data, intptr_t Len)
{
    C2PA_MemoryStreamContext* Memory=reinterpret_cast<C2PA_MemoryStreamContext*>(Context);
    if (!Memory || !Data || Len<0)
        return -1;

    size_t Size=Memory->Pos<Memory->Data.size()?Memory->Data.size()-Memory->Pos:0;
    if (Size>(size_t)Len)
        Size=(size_t)Len;
    if (Size)
        memcpy(Data, Memory->Data.data()+Memory->Pos, Size);
    Memory->Pos+=Size;
    return (intptr_t)Size;
}

//---------------------------------------------------------------------------
static intptr_t C2PA_MemorySeekCallback(StreamContext* Context, intptr_t Offset, C2paSeekMode Mode)
{
    C2PA_MemoryStreamContext* Memory=reinterpret_cast<C2PA_MemoryStreamContext*>(Context);
    if (!Memory)
        return -1;

    intptr_t Base=Mode==SEEK_SET?0:(intptr_t)(Mode==SEEK_CUR?Memory->Pos:Memory->Data.size());
    if (Base+Offset<0)
        return -1;
    Memory->Pos=(size_t)(Base+Offset);
    return Base+Offset;
}

//---------------------------------------------------------------------------
static intptr_t C2PA_MemoryWriteCallback(StreamContext* Context, const uint8_t* Data, intptr_t Len)
{
    C2PA_MemoryStreamContext* Memory=reinterpret_cast<C2PA_MemoryStreamContext*>(Context);
    if (!Memory || !Data || Len<0)
        return -1;

    if (Memory->Pos+(size_t)Len>Memory->Data.size())
        Memory->Data.resize(Memory->Pos+(size_t)Len);
    memcpy(&Memory->Data[0]+Memory->Pos, Data, (size_t)Len);
    Memory->Pos+=(size_t)Len;
    return Len;
}

//---------------------------------------------------------------------------
static intptr_t C2PA_MemoryFlushCallback(StreamContext*)
{
    return 0;
}

//***************************************************************************
// Helpers
//***************************************************************************

//---------------------------------------------------------------------------
//Same file name handling as ZenLib (fopen() does not support UTF-8 file names on Windows)
static FILE* C2PA_FileOpen(const Ztring& FileName, bool Write)
{
    #if defined(_WIN32)
        return _wfopen(FileName.To_Unicode().c_str(), Write?L"wb+":L"rb");
    #else
        return fopen(FileName.To_Local().c_str(), Write?"wb+":"rb");
    #endif
}

//---------------------------------------------------------------------------
//Content of an external manifest
static bool C2PA_FileRead(const Ztring& FileName, string& Data)
{
    static const size_t Size_Max=0x10000000; //Far more than what is expected
    FILE* F=C2PA_FileOpen(FileName, false);
    if (!F)
        return false;
    Data.clear();
    char Buffer[0x4000];
    size_t Size;
    while (Data.size()<Size_Max && (Size=fread(Buffer, 1, sizeof(Buffer), F))!=0)
        Data.append(Buffer, Size);
    bool ToReturn=!Data.empty() && feof(F) && !ferror(F);
    fclose(F);
    return ToReturn;
}

//---------------------------------------------------------------------------
//The C2PA library handles only RIFF, not RF64 and BW64, except if the manifest is not in the file
static bool C2PA_IsRiff(FILE* F)
{
    char Magic[4];
    bool ToReturn=fread(Magic, 1, 4, F)==4 && !memcmp(Magic, "RIFF", 4);
    rewind(F);
    return ToReturn;
}

//---------------------------------------------------------------------------
static string C2PA_CommandIssue; //Issue with the signing command, the library reports only that there is no signature
static string C2PA_LastError()
{
    string ToReturn;
    char* Error=c2pa_error();
    if (Error)
    {
        ToReturn=Error;
        c2pa_free(Error);
    }
    if (!C2PA_CommandIssue.empty())
    {
        ToReturn=C2PA_CommandIssue;
        C2PA_CommandIssue.clear();
    }
    return ToReturn.empty()?"unknown error":ToReturn;
}

//---------------------------------------------------------------------------
static void C2PA_Error(Riff_Handler* Handler, Riff_Base::global* Global, const string& Message)
{
    Handler->Errors<<Global->File_Name.To_UTF8()<<": "<<Message<<endl;
    Handler->PerFile_Error<<Message<<endl;
}

//---------------------------------------------------------------------------
static void C2PA_Warning(Riff_Handler* Handler, Riff_Base::global* Global, const string& Message)
{
    Handler->Warnings<<Global->File_Name.To_UTF8()<<": "<<Message<<endl;
    Handler->PerFile_Warning<<Message<<endl;
}

//---------------------------------------------------------------------------
//Verification was requested but could not be done, this must not be seen as a success
static void C2PA_ValidateError(Riff_Handler* Handler, Riff_Base::global* Global, const string& Message, const char* State="")
{
    if (!Global->VerifyC2PA)
        return;

    Global->C2PA->state=State;
    Global->C2PA->validationErrors.push_back(Message);
    C2PA_Error(Handler, Global, "C2PA validation failure, "+Message);
}

//---------------------------------------------------------------------------
static string Json_EscapeString(const string& Value)
{
    string Result;
    Result.reserve(Value.size()+2);
    for (size_t Pos=0; Pos<Value.size(); Pos++)
    {
        char C=Value[Pos];
        switch (C)
        {
            case '"' : Result+="\\\""; break;
            case '\\': Result+="\\\\"; break;
            case '\n': Result+="\\n"; break;
            case '\r': Result+="\\r"; break;
            case '\t': Result+="\\t"; break;
            default:
                if ((unsigned char)C<0x20)
                {
                    char Buffer[8];
                    snprintf(Buffer, sizeof(Buffer), "\\u%04x", (unsigned char)C);
                    Result+=Buffer;
                }
                else
                    Result+=C;
        }
    }
    return Result;
}

//---------------------------------------------------------------------------
//Version of the C2PA specification followed by the signed manifests
static const char* const C2PA_SpecVersion="\"2.4.0\"";

//---------------------------------------------------------------------------
static string C2PA_SoftwareAgent()
{
    string Version=NameVersion_Text();
    size_t Pos=Version.find_last_of(' ');
    string VersionNumber=Pos==string::npos?Version:Version.substr(Pos+1);
    return "\"name\":\"BWFMetaEdit\",\"version\":\""+Json_EscapeString(VersionNumber)+'"';
}

//---------------------------------------------------------------------------
//Current time, RFC 3339
static string C2PA_Now()
{
    string ToReturn=Ztring().Date_From_Seconds_1970((int64s)time(NULL)).To_UTF8(); //"UTC yyyy-mm-dd hh:mm:ss"
    if (ToReturn.size()!=23)
        return string();
    return ToReturn.substr(4, 10)+'T'+ToReturn.substr(15)+'Z';
}

//---------------------------------------------------------------------------
//Action done by BWF MetaEdit
static string C2PA_Action(const string& Name, const string& When, const string& Parameters)
{
    return "{\"action\":\""+Name+"\",\"softwareAgent\":{"+C2PA_SoftwareAgent()+'}'
          +(When.empty()?string():",\"when\":\""+When+'"')
          +(Parameters.empty()?string():",\"parameters\":{"+Parameters+'}')
          +'}';
}

//---------------------------------------------------------------------------
//Parameters of actions which are specific to BWF MetaEdit
static const char* const C2PA_Parameter_Prefix="net.mediaarea.bwfmetaedit.";
static string C2PA_Parameter(const char* Name, const string& Json)
{
    return string("\"")+C2PA_Parameter_Prefix+Name+"\":"+Json;
}

//---------------------------------------------------------------------------
static string C2PA_Parameter(const char* Name, const vector<string>& List)
{
    string Json;
    for (size_t Pos=0; Pos<List.size(); Pos++)
        Json+=(Json.empty()?"\"":",\"")+Json_EscapeString(List[Pos])+'"';
    return C2PA_Parameter(Name, '['+Json+']');
}

//---------------------------------------------------------------------------
//Name which is not in the standard, it must start with an Internet domain name (e.g. org.example.action)
static bool C2PA_IsSpecificName(const string& Name)
{
    bool IsStart=true; //Start of a component
    for (size_t Pos=0; Pos<Name.size(); Pos++)
    {
        char C=Name[Pos];
        bool IsAlphaNumeric=(C>='0' && C<='9') || (C>='A' && C<='Z') || (C>='a' && C<='z');
        if (!IsAlphaNumeric && (IsStart || (C!='.' && C!='-' && C!='_')))
            return false;
        IsStart=C=='.';
    }
    return !IsStart && Name.find('.')!=string::npos;
}

//---------------------------------------------------------------------------
//Checks the action declared by the user, a standard action relevant for audio or a specific one
//Returns the issue, or an empty string if there is no issue
static string C2PA_Action_Check(const string& Name, const string& SourceType)
{
    static const struct
    {
        const char* Name;
        bool        NeedsSourceType; //Creation, or modification which may be heard
    }
    Actions[]=
    {
        {"c2pa.changedSpeed",           true},
        {"c2pa.converted",              false},
        {"c2pa.created",                true},
        {"c2pa.deleted",                true},
        {"c2pa.dubbed",                 true},
        {"c2pa.edited",                 true},
        {"c2pa.edited.metadata",        false},
        {"c2pa.enhanced",               false},
        {"c2pa.filtered",               true},
        {"c2pa.mastered",               true},
        {"c2pa.published",              false},
        {"c2pa.remixed",                true},
        {"c2pa.repackaged",             false},
        {"c2pa.transcoded",             false},
        {"c2pa.trimmed",                true},
        {"c2pa.watermarked.unbound",    false},
    };
    for (size_t Pos=0; Pos<sizeof(Actions)/sizeof(*Actions); Pos++)
        if (Name==Actions[Pos].Name)
            return (Actions[Pos].NeedsSourceType && SourceType.empty())?"the action "+Name+" needs a digital source type (see --C2PA-Sign-Source-Type=)":string();

    return (Name.compare(0, 5, "c2pa.") && C2PA_IsSpecificName(Name))?string():"the action "+Name+" can not be declared alone, expected a standard action relevant for audio (e.g. c2pa.edited) or a name starting with an Internet domain name (e.g. org.example.action)";
}

//---------------------------------------------------------------------------
//Full name of the role of a person or of an organization, from this name or its short form. Empty if unknown
static string C2PA_IdentityRole(const string& Value)
{
    static const char* const Roles[]={"cawg.creator", "cawg.contributor", "cawg.editor", "cawg.producer", "cawg.publisher", "cawg.sponsor", "cawg.translator"};
    for (size_t Pos=0; Pos<sizeof(Roles)/sizeof(*Roles); Pos++)
        if (Value==Roles[Pos] || Value==Roles[Pos]+5)
            return Roles[Pos];
    return (Value.compare(0, 5, "cawg.") && C2PA_IsSpecificName(Value))?Value:string();
}

//---------------------------------------------------------------------------
//URL of a digital source type, from its URL or its IPTC code if relevant for audio. Empty if unknown
static string C2PA_SourceType(const string& Value)
{
    static const char* const Codes[]=
    {
        "algorithmicMedia", "algorithmicallyEnhanced", "composite", "compositeCapture", "compositeSynthetic",
        "compositeWithTrainedAlgorithmicMedia", "computationalCapture", "dataDrivenMedia", "digitalCapture",
        "digitalCreation", "humanEdits", "trainedAlgorithmicMedia", "virtualRecording",
    };
    if (!Value.compare(0, 7, "http://") || !Value.compare(0, 8, "https://"))
        return Value;
    for (size_t Pos=0; Pos<sizeof(Codes)/sizeof(*Codes); Pos++)
        if (Value==Codes[Pos])
            return "http://cv.iptc.org/newscodes/digitalsourcetype/"+Value;
    return string();
}

//---------------------------------------------------------------------------
//File name without its directory
static string C2PA_BaseFileName(const string& FileName)
{
    #if defined(_WIN32)
    size_t Pos=FileName.find_last_of("\\/");
    #else
    size_t Pos=FileName.rfind('/');
    #endif
    return Pos==string::npos?FileName:FileName.substr(Pos+1);
}

//---------------------------------------------------------------------------
//Trust list from the user if any, else the built-in one
template<size_t Count>
static string C2PA_TrustList_Get(const string& List, const char* const (&Default)[Count])
{
    string ToReturn=List;
    if (ToReturn.empty())
        for (size_t Pos=0; Pos<Count; Pos++)
            ToReturn+=Default[Pos];
    return ToReturn;
}

//---------------------------------------------------------------------------
//Trust anchors in the library settings. Kind: "manifest" (signers), "tsa" (timestamp authorities) or "cawg" (identities)
static string C2PA_TrustAnchors(const char* Kind, const string& Anchors, const string& URI=string())
{
    return string("{\"trust_kind\":\"")+Kind+"\","+(URI.empty()?string():"\"trust_uri\":\""+URI+"\",")+"\"trust_anchors\":\""+Json_EscapeString(Anchors)+"\"}";
}

//---------------------------------------------------------------------------
//Fields of the library settings about trust
static string C2PA_TrustSettings(Riff_Handler* Handler, C2paSettings* Settings)
{
    const string Signers=C2PA_TrustList_Get(Handler->C2PA_TrustList, C2PA_TrustList_Default);
    const string TSA=C2PA_TrustList_Get(Handler->C2PA_TSATrustList, C2PA_TSATrustList_Default);
    const string& User=Handler->C2PA_UserAnchors;
    const string Identities=Handler->C2PA_IdentityTrustList+User;

    //There is only one list for signers and timestamp authorities before c2pa-rs 0.91.0. Unknown fields are ignored, so an invalid value is accepted only by these versions
    if (c2pa_settings_update_from_string(Settings, "{\"trust\":{\"anchors\":0}}", "json")==0)
        return "\"trust\":{\"trust_anchors\":\""+Json_EscapeString(Signers+TSA)+'"'+(User.empty()?string():",\"user_anchors\":\""+Json_EscapeString(User)+'"')+'}'
              +(Identities.empty()?string():",\"cawg_trust\":{\"trust_anchors\":\""+Json_EscapeString(Identities)+"\"}");

    const string URI="https://raw.githubusercontent.com/c2pa-org/conformance-public/main/trust-list/";
    string Anchors=C2PA_TrustAnchors("manifest", Signers, Handler->C2PA_TrustList.empty()?URI+"C2PA-TRUST-LIST.pem":string())
                  +','+C2PA_TrustAnchors("tsa", TSA, Handler->C2PA_TSATrustList.empty()?URI+"C2PA-TSA-TRUST-LIST.pem":string());
    if (!User.empty())
        Anchors+=','+C2PA_TrustAnchors("manifest", User)+','+C2PA_TrustAnchors("tsa", User);
    if (!Identities.empty())
        Anchors+=','+C2PA_TrustAnchors("cawg", Identities);
    return "\"trust\":{\"anchors\":["+Anchors+"]}";
}

//---------------------------------------------------------------------------
//Hosts the library is permitted to contact, JSON content of an array. By default it contacts the ones which are in the
//content of the files (e.g. remote manifest, issuer of an identity), only the timestamp authority of the user is kept
static string C2PA_AllowedHosts(const string& TA_URL)
{
    size_t Host=TA_URL.find("://");
    if (Host==string::npos)
        return string();
    Host+=3;
    string Authority=TA_URL.substr(Host, TA_URL.find_first_of("/?#", Host)-Host);
    return '"'+Json_EscapeString(TA_URL.substr(0, Host)+Authority.substr(Authority.rfind('@')+1))+'"';
}

//---------------------------------------------------------------------------
//IngredientIsCreated: the source of the signed file is attributed to the signer
//Signer: signer for external manifests, it belongs to the context (it is deleted in case of error)
static C2paContext* C2PA_ContextNew(Riff_Handler* Handler, bool IngredientIsCreated=false, C2paSigner* Signer=NULL)
{
    C2paContextBuilder* Builder=c2pa_context_builder_new();
    if (!Builder)
    {
        if (Signer)
            c2pa_free(Signer);
        return NULL;
    }
    if (Signer && c2pa_context_builder_set_signer(Builder, Signer)!=0)
    {
        c2pa_free(Builder);
        return NULL;
    }

    C2paSettings* Settings=c2pa_settings_new();
    if (Settings)
    {
        //The previous signatures without timestamp (e.g. done offline) are timestamped at the same time as the new one
        string SettingsJson="{\"core\":{\"allowed_network_hosts\":["+C2PA_AllowedHosts(Handler->C2PA_SignTA_URL)+"]},"+C2PA_TrustSettings(Handler, Settings)+
                            ",\"builder\":{\"auto_timestamp_assertion\":{\"enabled\":true},\"created_assertion_labels\":[\"c2pa.time-stamp\""+(IngredientIsCreated?",\"c2pa.ingredient\"":"")+"]}}";

        bool SettingsOk=c2pa_settings_update_from_string(Settings, SettingsJson.c_str(), "json")==0
                     && c2pa_context_builder_set_settings(Builder, Settings)==0;
        c2pa_free(Settings);
        if (!SettingsOk)
        {
            c2pa_free(Builder);
            return NULL;
        }
    }

    return c2pa_context_builder_build(Builder);
}

//---------------------------------------------------------------------------
//ExternalData: content of the external manifest, empty if the manifest is in the file
static C2paReader* C2PA_ReaderNew(C2paContext* Context, C2paStream* Stream, const string& ExternalData)
{
    C2paReader* Reader=c2pa_reader_from_context(Context);
    if (!Reader)
        return NULL;
    if (ExternalData.empty())
        return c2pa_reader_with_stream(Reader, "audio/wav", Stream);
    return c2pa_reader_with_manifest_data_and_stream(Reader, "audio/wav", Stream, (const unsigned char*)ExternalData.data(), ExternalData.size());
}

//---------------------------------------------------------------------------
static bool C2PA_ValidationResults(Riff_Handler* Handler, Riff_Base::global* Global, const string& Json);

//---------------------------------------------------------------------------
void C2PA_Validate(Riff_Handler* Handler, Riff_Base::global* Global)
{
    if (!C2PA_Available() || !Handler || !Global || !Global->C2PA)
        return;

    if (Global->File_Name.empty())
        return;

    Global->C2PA->state.clear();
    Global->C2PA->stateDetails.clear();
    Global->C2PA->validationErrors.clear();
    Global->C2PA->validationWarnings.clear();

    C2PA_FileStreamContext FileContext;
    FileContext.F=C2PA_FileOpen(Global->File_Name, false);
    if (!FileContext.F)
    {
        C2PA_ValidateError(Handler, Global, "unable to open the file");
        return;
    }
    const Ztring& ExternalName=Global->C2PA->File_Name;
    string ExternalData;
    if (ExternalName.empty() && !C2PA_IsRiff(FileContext.F))
    {
        C2PA_ValidateError(Handler, Global, "RF64 and BW64 files are not supported by the C2PA library");
        fclose(FileContext.F);
        return;
    }
    if (!ExternalName.empty() && !C2PA_FileRead(ExternalName, ExternalData))
    {
        C2PA_ValidateError(Handler, Global, "unable to read the external manifest "+ExternalName.To_UTF8(), "Invalid");
        fclose(FileContext.F);
        return;
    }

    C2paContext* Context=C2PA_ContextNew(Handler);
    if (!Context)
    {
        string Message="unable to configure the C2PA library: "+C2PA_LastError();
        if (Global->VerifyC2PA)
            C2PA_ValidateError(Handler, Global, Message);
        else
            C2PA_Error(Handler, Global, "C2PA, "+Message); //The manifest can not be read, even if verification is not requested
        fclose(FileContext.F);
        return;
    }

    C2paReader* Reader=NULL;
    C2paStream* Stream=c2pa_create_stream(reinterpret_cast<StreamContext*>(&FileContext), C2PA_ReadCallback, C2PA_SeekCallback, NULL, NULL);
    if (Stream)
    {
        Reader=C2PA_ReaderNew(Context, Stream, ExternalData);
        c2pa_release_stream(Stream);
    }

    if (Reader)
    {
        char* ManifestJson=c2pa_reader_crjson(Reader);
        if (ManifestJson)
        {
            Global->C2PA->manifest=ManifestJson;
            c2pa_free(ManifestJson);
        }

        if (!Global->VerifyC2PA)
        {
            c2pa_free(Reader);
            c2pa_free(Context);
            fclose(FileContext.F);
            return;
        }

        bool HasState=false;
        char* DetailedJson=c2pa_reader_detailed_json(Reader);
        if (DetailedJson)
        {
            HasState=C2PA_ValidationResults(Handler, Global, DetailedJson);
            c2pa_free(DetailedJson);
        }
        if (!HasState)
            C2PA_ValidateError(Handler, Global, "unable to get the validation status", "Invalid");

        c2pa_free(Reader);
    }
    else
        C2PA_ValidateError(Handler, Global, "unable to read the manifest: "+C2PA_LastError(), "Invalid");

    c2pa_free(Context);
    fclose(FileContext.F);
}

//---------------------------------------------------------------------------
static json_value_s* Json_Find(json_value_s* Value, const char* Name)
{
    json_object_s* Object=Value?json_value_as_object(Value):NULL;
    if (Object)
        for (json_object_element_s* Element=Object->start; Element; Element=Element->next)
            if (Element->name && Element->name->string && !strcmp(Element->name->string, Name))
                return Element->value;
    return NULL;
}

//---------------------------------------------------------------------------
static string Json_Text(json_value_s* Value)
{
    json_string_s* String=Value?json_value_as_string(Value):NULL;
    return (String && String->string)?string(String->string, String->string_size):string();
}

//---------------------------------------------------------------------------
static string Json_Write(const json_value_s* Value)
{
    string ToReturn;
    size_t Size=0;
    void* Buffer=json_write_minified(Value, &Size);
    if (Buffer)
    {
        if (Size)
            ToReturn.assign((const char*)Buffer, Size-1); //Size includes the terminating null character
        free(Buffer);
    }
    return ToReturn;
}

//---------------------------------------------------------------------------
//Writes a JSON object, some fields (name and JSON content) being replaced, or added if they are not present
typedef vector<pair<string, string> > json_fields;
static string Json_Write(json_value_s* Value, const json_fields& Fields)
{
    string ToReturn;
    vector<bool> IsWritten(Fields.size());
    json_object_s* Object=Value?json_value_as_object(Value):NULL;
    if (Object)
        for (json_object_element_s* Element=Object->start; Element; Element=Element->next)
        {
            string Name(Element->name->string, Element->name->string_size);
            size_t Pos=0;
            while (Pos<Fields.size() && Fields[Pos].first!=Name)
                Pos++;
            ToReturn+=(ToReturn.empty()?"{\"":",\"")+Json_EscapeString(Name)+"\":";
            if (Pos<Fields.size())
            {
                ToReturn+=Fields[Pos].second;
                IsWritten[Pos]=true;
            }
            else
                ToReturn+=Json_Write(Element->value);
        }
    for (size_t Pos=0; Pos<Fields.size(); Pos++)
        if (!IsWritten[Pos])
            ToReturn+=(ToReturn.empty()?"{\"":",\"")+Json_EscapeString(Fields[Pos].first)+"\":"+Fields[Pos].second;
    return ToReturn.empty()?string("{}"):ToReturn+'}';
}

//---------------------------------------------------------------------------
struct json_document
{
    json_value_s* Root; //NULL if this is not a valid JSON content

    json_document(const string& Source) : Root(json_parse(Source.data(), Source.size())) {}
    ~json_document() {free(Root);}

private:
    json_document(const json_document&);
    json_document& operator=(const json_document&);
};

//***************************************************************************
// Validation results
//***************************************************************************

//---------------------------------------------------------------------------
//Last part of the URL of an assertion or of a manifest
static string C2PA_Label(json_value_s* HashedUri)
{
    string Url=Json_Text(Json_Find(HashedUri, "url"));
    return Url.substr(Url.rfind('/')+1);
}

//---------------------------------------------------------------------------
//Label of the manifest in an URL, e.g. self#jumbf=/c2pa/urn:c2pa:F9168C5E/c2pa.assertions/c2pa.actions.v2, empty if the URL is
//relative to a manifest
static string C2PA_ManifestLabel(json_value_s* HashedUri)
{
    string Url=Json_Text(Json_Find(HashedUri, "url"));
    size_t Begin=Url.find('=')+1;
    if (!Url.compare(Begin, 1, "/"))
        Begin++;
    if (Url.compare(Begin, 5, "c2pa/"))
        return string();
    Begin+=5;
    return Url.substr(Begin, Url.find('/', Begin)-Begin);
}

//---------------------------------------------------------------------------
static json_object_element_s* Json_First(json_value_s* Value)
{
    json_object_s* Object=Value?json_value_as_object(Value):NULL;
    return Object?Object->start:NULL;
}

//---------------------------------------------------------------------------
static json_array_element_s* Json_FirstItem(json_value_s* Value)
{
    json_array_s* Array=Value?json_value_as_array(Value):NULL;
    return Array?Array->start:NULL;
}

//---------------------------------------------------------------------------
//Labels with several instances have a number at the end, e.g. c2pa.ingredient.v3__1
static bool C2PA_LabelIs(const json_string_s* Label, const char* Name)
{
    size_t Size=strlen(Name);
    return !strncmp(Label->string, Name, Size) && (!Label->string[Size] || !strncmp(Label->string+Size, ".v", 2) || !strncmp(Label->string+Size, "__", 2));
}

//---------------------------------------------------------------------------
//Results about the identity of a person or of an organization (CAWG), the validity of the manifest does not depend on them.
//Before c2pa-rs 0.91.0, they have the same codes as the ones about the signer of the manifest
static bool C2PA_IsIdentity(const string& Code, json_value_s* HashedUri)
{
    return !Code.compare(0, 5, "cawg.") || (!C2PA_Label(HashedUri).compare(0, 13, "cawg.identity") && Code.compare(0, 10, "assertion."));
}

//---------------------------------------------------------------------------
//Manifest of an ingredient, empty if this assertion is not an ingredient or if this ingredient has no manifest
static string C2PA_IngredientManifest(json_object_element_s* Assertion)
{
    if (!C2PA_LabelIs(Assertion->name, "c2pa.ingredient"))
        return string();
    json_value_s* Manifest=Json_Find(Assertion->value, "activeManifest");
    return C2PA_ManifestLabel(Manifest?Manifest:Json_Find(Assertion->value, "c2pa_manifest")); //Before version 3
}

//---------------------------------------------------------------------------
typedef map<string, json_value_s*> c2pa_manifests; //Assertions of each manifest, by label of the manifest

//---------------------------------------------------------------------------
//Count of uses of each manifest, by the first one or by a manifest which is used. The manifests not used by the active one are
//ignored, as recommended by the specification: they are not verified, and anybody can add them because their list is not signed
//WithInputs: also the inputs of a tool ("inputTo"), they are not verified before c2pa-rs 0.91.0
static map<string, size_t> C2PA_Uses(const c2pa_manifests& Manifests, const string& First, bool WithInputs, const set<string>& Ignored=set<string>())
{
    map<string, size_t> Uses;
    Uses[First]=1;
    vector<string> List(1, First);
    for (size_t Pos=0; Pos<List.size(); Pos++)
    {
        c2pa_manifests::const_iterator Manifest=Manifests.find(List[Pos]);
        for (json_object_element_s* Assertion=Manifest==Manifests.end()?NULL:Json_First(Manifest->second); Assertion; Assertion=Assertion->next)
        {
            string Label=C2PA_IngredientManifest(Assertion);
            if (!Label.empty() && !Ignored.count(Label) && (WithInputs || Json_Text(Json_Find(Assertion->value, "relationship"))!="inputTo") && ++Uses[Label]==1)
                List.push_back(Label);
        }
    }
    return Uses;
}

//---------------------------------------------------------------------------
//Results about the identities, by manifest. All of them are in the results of the active manifest, also the ones about the
//previous manifests, and their URL does not say which one it is if there are several identities in a manifest, so they are counted
struct c2pa_identities
{
    struct results
    {
        size_t Certificate; //Trusted or not
        size_t Certificate_IsTrusted;
        size_t Signature_IsValid;
        bool IsInvalid; //What is signed does not correspond to the manifest
        bool IsFailure;

        results() : Certificate(0), Certificate_IsTrusted(0), Signature_IsValid(0), IsInvalid(false), IsFailure(false) {}
    };
    map<string, results> Manifests; //By label of the manifest
    bool IsDone;

    c2pa_identities() : IsDone(false) {}

    void Add(json_value_s* Results, bool IsFailure)
    {
        for (json_array_element_s* Item=Json_FirstItem(Results); Item; Item=Item->next)
        {
            IsDone=true;
            string Code=Json_Text(Json_Find(Item->value, "code"));
            if (!C2PA_IsIdentity(Code, Item->value))
                continue;
            results& Manifest=Manifests[C2PA_ManifestLabel(Item->value)];
            if (IsFailure)
            {
                Manifest.IsFailure=true;
                if (!Code.compare(0, 14, "cawg.identity.") && Code!="cawg.identity.sig_type.unknown")
                    Manifest.IsInvalid=true;
            }
            if (Code=="signingCredential.trusted" || Code=="cawg.x509.credential.trusted")
            {
                Manifest.Certificate++;
                Manifest.Certificate_IsTrusted++;
            }
            else if (Code=="signingCredential.untrusted" || Code=="cawg.x509.credential.untrusted")
                Manifest.Certificate++;
            else if (Code=="cawg.identity.well-formed" && !IsFailure)
                Manifest.Signature_IsValid++;
        }
    }

    void AddAll(json_value_s* Results)
    {
        Add(Json_Find(Results, "success"), false);
        Add(Json_Find(Results, "failure"), true);
    }

    //Issue with at least one of the identities of a manifest, NULL if there is no issue. Before c2pa-rs 0.91.0, there is no
    //failure if a signature is not valid, and its certificate is trusted, so the result about each signature is mandatory
    const char* Issue(const string& Manifest, json_value_s* Assertions, size_t Uses) const
    {
        size_t Count=0, Count_X509=0;
        for (json_object_element_s* Assertion=Json_First(Assertions); Assertion; Assertion=Assertion->next)
            if (C2PA_LabelIs(Assertion->name, "cawg.identity"))
            {
                Count++;
                if (Json_Text(Json_Find(Json_Find(Assertion->value, "signer_payload"), "sig_type"))=="cawg.x509.cose")
                    Count_X509++;
            }
        if (!Count)
            return NULL;
        if (!IsDone)
            return "not verified";
        map<string, results>::const_iterator Item=Manifests.find(Manifest);
        results Results=Item==Manifests.end()?results():Item->second;
        if (Results.IsInvalid || Results.Signature_IsValid<Count_X509 || Results.Signature_IsValid<Results.Certificate)
            return "not valid";
        if (Item==Manifests.end() || (Count>1 && Uses>1)) //In the second case, the results may be counted several times
            return "not verified";
        return Results.Certificate_IsTrusted<Count || Results.IsFailure?"not trusted":NULL;
    }
};

//---------------------------------------------------------------------------
//For the results recorded in an ingredient assertion, the list where they are is not used: nobody verifies it, and there is only one
//list before version 3. As in the library, an unknown code is a failure
static bool C2PA_IsFailure(const string& Code)
{
    static const char* const Names[]=
    {
        ".match", ".validated", ".trusted", ".insideValidity", ".notRevoked", ".accessible", ".additionalExclusionsPresent",
        ".deprecated", ".unknownProvenance", ".unreferenced", ".ocsp.skipped", ".ocsp.inaccessible", ".ocsp.unknown",
    };

    if (!Code.compare(0, 10, "timeStamp.") || !Code.compare(0, 14, "timeOfSigning."))
        return false; //The manifest is valid without its date
    for (size_t Pos=0; Pos<sizeof(Names)/sizeof(*Names); Pos++)
    {
        size_t Size=strlen(Names[Pos]);
        if (Code.size()>Size && !Code.compare(Code.size()-Size, Size, Names[Pos]))
            return false;
    }
    return true;
}

//---------------------------------------------------------------------------
//Result about a manifest
struct c2pa_status
{
    string Code;
    string Url;
    string Explanation;
    string Manifest;        //Label of the manifest it is about
    bool Manifest_IsInUrl;
    string Source;          //Label of the manifest where it is recorded, empty if it is from the library
    bool IsKnown;           //By the signer of the manifest where it is recorded
    bool IsFailure;
    bool IsIdentity;

    //Manifest_Default: if the URL is relative or does not say where it is
    c2pa_status(json_value_s* Status, bool IsFailure_, const c2pa_manifests& Manifests, const string& Manifest_Default, const string& Source_)
        : Code(Json_Text(Json_Find(Status, "code"))), Url(Json_Text(Json_Find(Status, "url"))), Explanation(Json_Text(Json_Find(Status, "explanation"))),
          Manifest(C2PA_ManifestLabel(Status)), Source(Source_), IsKnown(false), IsFailure(IsFailure_), IsIdentity(C2PA_IsIdentity(Code, Status))
    {
        if (Manifest.empty() && Manifests.count(Url))
            Manifest=Url;
        else if (Manifest.empty() && !Manifest_Default.empty() && !Url.compare(0, 11, "self#jumbf="))
        {
            Manifest=Manifest_Default;
            Url.insert(11, "/c2pa/"+Manifest+'/');
        }
        Manifest_IsInUrl=!Manifest.empty();
        if (!Manifest_IsInUrl)
            Manifest=Manifest_Default;
        if (!Source.empty() && C2PA_IsFailure(Code))
            IsFailure=true;
    }

    string Key() const
    {
        return Code+' '+Url;
    }

    string Message() const
    {
        return "code: "+Code+" url: "+Url+" explanation: "+Explanation;
    }

    //The manifest is not the one which was signed or used, so its content is from anybody
    bool IsModified() const
    {
        static const char* const Codes[]=
        {
            "assertion.hashedURI.mismatch", "assertion.undeclared", "claimSignature.mismatch", "claimSignature.missing",
            "ingredient.claimSignature.mismatch", "ingredient.claimSignature.missing", "ingredient.hashedURI.mismatch", "ingredient.manifest.mismatch",
        };
        return IsFailure && find(Codes, Codes+sizeof(Codes)/sizeof(*Codes), Code)!=Codes+sizeof(Codes)/sizeof(*Codes);
    }
};
typedef vector<c2pa_status> c2pa_statuses;

//---------------------------------------------------------------------------
static void C2PA_Statuses(c2pa_statuses& Statuses, json_value_s* Results, const c2pa_manifests& Manifests, const string& Manifest_Default, const string& Source=string())
{
    static const char* const Names[]={"success", "informational", "failure"};
    for (size_t Pos=0; Pos<sizeof(Names)/sizeof(*Names); Pos++)
        for (json_array_element_s* Item=Json_FirstItem(Json_Find(Results, Names[Pos])); Item; Item=Item->next)
            Statuses.push_back(c2pa_status(Item->value, Pos==2, Manifests, Manifest_Default, Source));
}

//---------------------------------------------------------------------------
//Adds the results about the previous manifests recorded in the manifests when they were signed, to the ones from the library, which
//has only the differences. Such a result is known by a signer only if it is recorded in a manifest which uses the one it is about,
//and which is used by the active manifest without any modified or not verified manifest between them
static void C2PA_RecordedStatuses(c2pa_statuses& Statuses, const c2pa_manifests& Manifests, const string& Active)
{
    size_t Begin=Statuses.size();
    for (c2pa_manifests::const_iterator Source=Manifests.begin(); Source!=Manifests.end(); ++Source)
        for (json_object_element_s* Assertion=Json_First(Source->second); Assertion; Assertion=Assertion->next)
        {
            if (!C2PA_LabelIs(Assertion->name, "c2pa.ingredient"))
                continue;
            string Manifest=C2PA_IngredientManifest(Assertion);
            json_value_s* Results=Json_Find(Assertion->value, "validationResults");
            C2PA_Statuses(Statuses, Json_Find(Results, "activeManifest"), Manifests, Manifest, Source->first);
            for (json_array_element_s* Item=Json_FirstItem(Json_Find(Results, "ingredientDeltas")); Item; Item=Item->next)
                C2PA_Statuses(Statuses, Json_Find(Item->value, "validationDeltas"), Manifests, Manifest, Source->first);
            for (json_array_element_s* Item=Json_FirstItem(Json_Find(Assertion->value, "validationStatus")); Item; Item=Item->next) //Before version 3
                Statuses.push_back(c2pa_status(Item->value, false, Manifests, Manifest, Source->first));
        }

    set<string> Modified;
    for (size_t Pos=0; Pos<Statuses.size(); Pos++)
        if (Statuses[Pos].IsModified())
            Modified.insert(Statuses[Pos].Manifest);
    map<string, size_t> Uses_Intact=C2PA_Uses(Manifests, Active, false, Modified);
    map<string, size_t> Uses_Source;
    for (size_t Pos=Begin; Pos<Statuses.size(); Pos++)
    {
        c2pa_status& Status=Statuses[Pos];
        if (!Uses_Intact.count(Status.Source))
            continue;
        if (Pos==Begin || Status.Source!=Statuses[Pos-1].Source)
            Uses_Source=C2PA_Uses(Manifests, Status.Source, true);
        Status.IsKnown=Status.Manifest.empty() || (Status.Manifest!=Status.Source && Uses_Source.count(Status.Manifest));
    }
}

//---------------------------------------------------------------------------
struct c2pa_validation
{
    bool IsDone;
    bool IsInvalid;
    bool Manifest_IsInvalid; //Else the only failure is about the content of the file, it was modified after the signature
    bool IsTrusted;
    bool IsUntrusted; //Not always the opposite, there may be no result about it, or different results at different dates
    bool Signature_IsValid;
    bool Signature_IsInsideValidity;
    bool TimeStamp_IsTrusted;
    bool TimeStamp_IsUntrusted;

    c2pa_validation() : IsDone(false), IsInvalid(false), Manifest_IsInvalid(false), IsTrusted(false), IsUntrusted(false), Signature_IsValid(false), Signature_IsInsideValidity(false), TimeStamp_IsTrusted(false), TimeStamp_IsUntrusted(false) {}

    void Add(const c2pa_status& Status)
    {
        const string& Code=Status.Code;
        if (Status.IsIdentity)
            return;
        if (!Code.compare(0, 10, "timeStamp."))
        {
            TimeStamp_IsTrusted|=Code=="timeStamp.trusted";
            TimeStamp_IsUntrusted|=Code!="timeStamp.trusted" && Code!="timeStamp.validated";
        }
        else if (Code=="signingCredential.untrusted" || (Status.IsFailure && Code=="signingCredential.trusted"))
            IsUntrusted=true;
        else if (Code=="signingCredential.trusted")
            IsTrusted=true;
        else if (Status.IsFailure)
        {
            IsInvalid=IsDone=true;
            Manifest_IsInvalid|=Code.find("Hash.mismatch")==string::npos; //The name of the hash depends on the format, e.g. assertion.dataHash.mismatch
        }
        else if (Code=="claimSignature.validated")
            Signature_IsValid=IsDone=true;
        else if (Code=="claimSignature.insideValidity")
            Signature_IsInsideValidity=true;
    }

    void Add(const c2pa_statuses& Statuses)
    {
        for (size_t Pos=0; Pos<Statuses.size(); Pos++)
            Add(Statuses[Pos]);
    }

    //Recent: only what is different. The certificates may be trusted or not depending on the date and on the lists
    void Update(const c2pa_validation& Recent)
    {
        IsDone|=Recent.IsDone;
        IsInvalid|=Recent.IsInvalid;
        Manifest_IsInvalid|=Recent.Manifest_IsInvalid;
        Signature_IsValid|=Recent.Signature_IsValid;
        Signature_IsInsideValidity|=Recent.Signature_IsInsideValidity;
        if (Recent.IsTrusted || Recent.IsUntrusted)
        {
            IsTrusted=Recent.IsTrusted;
            IsUntrusted=Recent.IsUntrusted;
        }
        if (Recent.TimeStamp_IsTrusted || Recent.TimeStamp_IsUntrusted)
        {
            TimeStamp_IsTrusted=Recent.TimeStamp_IsTrusted;
            TimeStamp_IsUntrusted=Recent.TimeStamp_IsUntrusted;
        }
    }

    const char* Get() const
    {
        if (!IsDone)
            return "Not verified";
        if (IsInvalid)
            return Manifest_IsInvalid?"Invalid":"Invalid (content modified after the signature)";
        return !IsTrusted?"Valid (signer not trusted)":(IsUntrusted?"Valid (signer not always trusted)":"Trusted");
    }
};

//---------------------------------------------------------------------------
static void C2PA_StatusMessages(json_value_s* Results, vector<string>& Messages, vector<string>& Messages_Identity)
{
    for (json_array_element_s* Item=Json_FirstItem(Results); Item; Item=Item->next)
    {
        c2pa_status Status(Item->value, false, c2pa_manifests(), string(), string());
        (Status.IsIdentity?Messages_Identity:Messages).push_back(Status.Message());
    }
}

//---------------------------------------------------------------------------
//Json: detailed result from the library
//Returns false if there is no status
static bool C2PA_ValidationResults(Riff_Handler* Handler, Riff_Base::global* Global, const string& Json)
{
    json_document Document(Json);
    string& State=Global->C2PA->state;
    string& Details=Global->C2PA->stateDetails;
    vector<string>& Errors=Global->C2PA->validationErrors;
    vector<string>& Warnings=Global->C2PA->validationWarnings;
    vector<string>& Errors_Identity=Handler->C2PA_IdentityTrustList.empty()?Warnings:Errors; //Without list, we can not say that there is a problem

    json_value_s* Results=Json_Find(Document.Root, "validation_results");
    json_value_s* Active=Json_Find(Results, "activeManifest");
    C2PA_StatusMessages(Json_Find(Active, "failure"), Errors, Errors_Identity);
    C2PA_StatusMessages(Json_Find(Active, "informational"), Warnings, Warnings);
    c2pa_identities Identities;
    Identities.AddAll(Active);

    string Active_Label=Json_Text(Json_Find(Document.Root, "active_manifest"));
    c2pa_manifests Manifests;
    for (json_object_element_s* Manifest=Json_First(Json_Find(Document.Root, "manifests")); Manifest; Manifest=Manifest->next)
        Manifests[Manifest->name->string]=Json_Find(Manifest->value, "assertion_store");
    map<string, size_t> Uses=C2PA_Uses(Manifests, Active_Label, true);
    map<string, size_t> Uses_Verified=C2PA_Uses(Manifests, Active_Label, false);

    c2pa_statuses Statuses;
    C2PA_Statuses(Statuses, Active, Manifests, Active_Label);
    c2pa_validation Validation;
    Validation.Add(Statuses);
    Statuses.clear();
    for (json_array_element_s* Item=Json_FirstItem(Json_Find(Results, "ingredientDeltas")); Item; Item=Item->next)
    {
        json_value_s* Deltas=Json_Find(Item->value, "validationDeltas");
        C2PA_StatusMessages(Json_Find(Deltas, "failure"), Errors, Errors_Identity);
        C2PA_Statuses(Statuses, Deltas, Manifests, string());
        Identities.AddAll(Deltas);
    }
    c2pa_validation Previous; //Previous manifests, only what is different from their validation when they were used
    Previous.Add(Statuses);

    for (c2pa_manifests::const_iterator Manifest=Manifests.begin(); Manifest!=Manifests.end(); ++Manifest)
        if (!Uses.count(Manifest->first))
            Warnings.push_back("the manifest "+Manifest->first+" is ignored, it is not used by the active manifest");
        else if (!Uses_Verified.count(Manifest->first))
            Warnings.push_back("the manifest "+Manifest->first+" may be not verified, it is only the input of a tool");

    //Failures not provided by the library because they are recorded in a manifest
    set<string> Failures;
    for (size_t Pos=0; Pos<Statuses.size(); Pos++)
        if (Statuses[Pos].IsFailure)
            Failures.insert(Statuses[Pos].Key());
    C2PA_RecordedStatuses(Statuses, Manifests, Active_Label);
    for (int IsKnown=1; IsKnown>=0; IsKnown--)
        for (size_t Pos=0; Pos<Statuses.size(); Pos++)
        {
            const c2pa_status& Status=Statuses[Pos];
            if (Status.Source.empty() || Status.IsKnown!=(bool)IsKnown || !Status.IsFailure || Status.IsIdentity
             || (Status.Manifest_IsInUrl && !Uses.count(Status.Manifest)) || !Failures.insert(Status.Key()).second)
                continue;
            if (!IsKnown)
            {
                Errors.push_back(Status.Message()+", recorded in the manifest "+Status.Source+" which is not used, not verified or modified");
                Previous.Add(Status);
            }
            else if (Status.Code!="signingCredential.untrusted") //It depends on the lists used at this time
                Warnings.push_back("known by the signer of the manifest "+Status.Source+", "+Status.Message());
        }

    //The status from the library also depends on the identities (all failures or only some of them, depending on its version)
    State=Json_Text(Json_Find(Document.Root, "validation_state"));
    if (!Identities.Manifests.empty() && State!="Trusted" && Validation.Signature_IsValid && Validation.Signature_IsInsideValidity && !Validation.IsInvalid)
        State=Validation.IsTrusted?"Trusted":"Valid";
    if (!State.empty() && Previous.IsInvalid)
        State="Invalid";
    else if (State=="Trusted" && Previous.IsUntrusted)
        State="Valid";
    if (State=="Valid")
        Details=Validation.IsTrusted?"signer of a previous manifest not trusted":"signer not trusted";

    //We do not say anything about the identities if the manifest is not valid
    if (State=="Trusted" || State=="Valid")
    {
        vector<string> Labels(1, Active_Label);
        for (map<string, size_t>::const_iterator Use=Uses.begin(); Use!=Uses.end(); ++Use)
            if (Use->first!=Active_Label)
                Labels.push_back(Use->first);
        string Identity_Issue;
        bool Identity_IsInvalid=false;
        for (size_t Pos=0; Pos<Labels.size(); Pos++)
        {
            const char* Issue=Identities.Issue(Labels[Pos], Manifests[Labels[Pos]], Uses[Labels[Pos]]);
            if (!Issue)
                continue;
            bool IsInvalid=!strcmp(Issue, "not valid");
            string Where="cawg.identity"+(Pos?" of the previous manifest "+Labels[Pos]:string());
            if (IsInvalid)
                Errors.push_back("the signature of an identity ("+Where+") is not valid");
            else if (!strcmp(Issue, "not verified"))
                Errors_Identity.push_back("unable to verify an identity ("+Where+")");
            if (Identity_Issue.empty() || (IsInvalid && !Identity_IsInvalid))
                Identity_Issue=string("identity ")+(Pos?"of a previous manifest ":"")+Issue;
            Identity_IsInvalid|=IsInvalid;
        }
        if (!Identity_Issue.empty())
            Details+=(Details.empty()?"":", ")+Identity_Issue;
    }
    if (State=="Invalid" && Errors.empty()) //Should not happen, but it must not be handled as a success
        Errors.push_back("the C2PA library does not provide the reason");

    for (size_t Pos=0; Pos<Errors.size(); Pos++)
        C2PA_Error(Handler, Global, "C2PA validation failure, "+Errors[Pos]);
    for (size_t Pos=0; Pos<Warnings.size(); Pos++)
        C2PA_Warning(Handler, Global, "C2PA validation warning, "+Warnings[Pos]);

    return !State.empty();
}

//***************************************************************************
// History
//***************************************************************************

//---------------------------------------------------------------------------
enum history_name
{
    History_Manifest,           //1 is the oldest
    History_Title,
    History_Action,
    History_Date,               //As declared
    History_Software,
    History_Description,
    History_Details,            //All what is not elsewhere
    History_SourceType,
    History_Ingredient,
    History_AttributedToSigner, //"No" if the action is only declared by a user
    History_AllActionsIncluded,
    History_ClaimGenerator,
    History_Signer,
    History_Identity,           //Persons or organizations which confirm the content of the manifest
    History_SignatureDate,      //From the timestamp authority
    History_Status,             //Of the manifest
    History_ManifestID,
    History_Max
};

//---------------------------------------------------------------------------
static const char* const History_Names[History_Max]=
{
    "Manifest",
    "Title",
    "Action",
    "Date",
    "Software",
    "Description",
    "Details",
    "SourceType",
    "Ingredient",
    "AttributedToSigner",
    "AllActionsIncluded",
    "ClaimGenerator",
    "Signer",
    "Identity",
    "SignatureDate",
    "Status",
    "ManifestID",
};

//---------------------------------------------------------------------------
static void C2PA_History_Append(string& List, const string& Value, const char* Separator)
{
    if (!Value.empty())
        List+=(List.empty()?"":Separator)+Value;
}

//---------------------------------------------------------------------------
static string C2PA_History_Text(json_value_s* Value)
{
    if (Value->type==json_type_string)
        return Json_Text(Value);
    if (Value->type!=json_type_array)
        return Json_Write(Value);
    string ToReturn;
    for (json_array_element_s* Item=Json_FirstItem(Value); Item; Item=Item->next)
        C2PA_History_Append(ToReturn, C2PA_History_Text(Item->value), ", ");
    return ToReturn;
}

//---------------------------------------------------------------------------
//Details of an action, except the names which have their own column, sorted because the order in a manifest is random
static void C2PA_History_Details(map<string, string>& Details, json_value_s* Value, const char* const* Ignored)
{
    static const size_t Prefix_Size=strlen(C2PA_Parameter_Prefix);
    for (json_object_element_s* Element=Json_First(Value); Element; Element=Element->next)
    {
        size_t Pos=0;
        while (Ignored[Pos] && strcmp(Ignored[Pos], Element->name->string))
            Pos++;
        if (Ignored[Pos])
            continue;
        string Name=Element->name->string;
        if (!Name.compare(0, Prefix_Size, C2PA_Parameter_Prefix))
            Name.erase(0, Prefix_Size);
        Details[Name]=C2PA_History_Text(Element->value);
    }
}

//---------------------------------------------------------------------------
//Text if this is the version 1 of the actions, else an object which has a name and an optional version
static string C2PA_History_Software(json_value_s* Value)
{
    string ToReturn=Json_Text(Value);
    C2PA_History_Append(ToReturn, Json_Text(Json_Find(Value, "name")), " ");
    C2PA_History_Append(ToReturn, Json_Text(Json_Find(Value, "version")), " ");
    return ToReturn;
}

//---------------------------------------------------------------------------
static string C2PA_History_Ingredient(json_value_s* Assertions, json_value_s* HashedUri)
{
    json_value_s* Ingredient=Json_Find(Assertions, C2PA_Label(HashedUri).c_str());
    string ToReturn=Json_Text(Json_Find(Ingredient, "dc:title"));
    string Relationship=Json_Text(Json_Find(Ingredient, "relationship"));
    if (!Relationship.empty())
        C2PA_History_Append(ToReturn, '('+Relationship+')', " ");
    return ToReturn;
}

//---------------------------------------------------------------------------
//Same format for all UTC dates
static string C2PA_History_Date(json_value_s* Value)
{
    string ToReturn=Json_Text(Value);
    if (ToReturn.size()>6 && !ToReturn.compare(ToReturn.size()-6, 6, "+00:00"))
        ToReturn.replace(ToReturn.size()-6, 6, "Z");
    return ToReturn;
}

//---------------------------------------------------------------------------
static string C2PA_History_Signer(json_value_s* Signature)
{
    json_value_s* Subject=Json_Find(Json_Find(Signature, "certificateInfo"), "subject");
    string ToReturn=Json_Text(Json_Find(Subject, "CN"));
    string Organization=Json_Text(Json_Find(Subject, "O"));
    if (ToReturn.empty())
        return Organization;
    return (Organization.empty() || Organization==ToReturn)?ToReturn:(ToReturn+" ("+Organization+')');
}

//---------------------------------------------------------------------------
static string C2PA_History_Identity(json_value_s* Identity)
{
    json_value_s* Signature=Json_Find(Identity, "signature");
    string ToReturn=C2PA_History_Signer(Signature);
    for (json_array_element_s* Item=Json_FirstItem(Json_Find(Signature, "verifiedIdentities")); Item; Item=Item->next) //Without certificate, e.g. accounts of social media
    {
        string Name=Json_Text(Json_Find(Item->value, "username"));
        if (Name.empty())
            Name=Json_Text(Json_Find(Item->value, "name"));
        string Provider=Json_Text(Json_Find(Json_Find(Item->value, "provider"), "name"));
        if (!Provider.empty())
            C2PA_History_Append(Name, '('+Provider+')', " ");
        C2PA_History_Append(ToReturn, Name, ", ");
    }
    if (ToReturn.empty())
        ToReturn="Unknown";
    for (json_array_element_s* Item=Json_FirstItem(Json_Find(Json_Find(Identity, "signer_payload"), "role")); Item; Item=Item->next)
    {
        string Role=Json_Text(Item->value);
        C2PA_History_Append(ToReturn, Role.substr(Role.compare(0, 5, "cawg.")?0:5), ", ");
    }
    return ToReturn;
}

//---------------------------------------------------------------------------
vector<string> C2PA_History_Names()
{
    return vector<string>(History_Names, History_Names+History_Max);
}

//---------------------------------------------------------------------------
vector<vector<string> > C2PA_History(const string& Manifests, const string& Status)
{
    vector<vector<string> > ToReturn;
    json_document Document(Manifests);

    //The active manifest is first, then the most recent
    vector<json_value_s*> List;
    c2pa_manifests Store;
    for (json_array_element_s* Item=Json_FirstItem(Json_Find(Document.Root, "manifests")); Item; Item=Item->next)
        if (Store.insert(make_pair(Json_Text(Json_Find(Item->value, "label")), Json_Find(Item->value, "assertions"))).second) //The library provides only one of them, several times, if there are several manifests with the same label
            List.push_back(Item->value);
    if (List.empty())
    {
        vector<string> Item(History_Max);
        Item[History_Status]=Status;
        ToReturn.push_back(Item);
        return ToReturn;
    }
    string Active=Json_Text(Json_Find(List[0], "label"));
    map<string, size_t> Uses=C2PA_Uses(Store, Active, true);
    map<string, size_t> Uses_Verified=C2PA_Uses(Store, Active, false);

    //Validation when the manifests were used, then the last one, which has only the differences
    c2pa_statuses Statuses;
    c2pa_identities Identities;
    for (size_t Pos=0; Pos<List.size(); Pos++)
    {
        json_value_s* Results=Json_Find(List[Pos], "validationResults");
        Identities.AddAll(Results);
        C2PA_Statuses(Statuses, Results, Store, Json_Text(Json_Find(List[Pos], "label")));
        for (json_array_element_s* Item=Json_FirstItem(Json_Find(List[Pos], "ingredientDeltas")); Item; Item=Item->next)
            C2PA_Statuses(Statuses, Json_Find(Item->value, "validationDeltas"), Store, string());
    }
    C2PA_RecordedStatuses(Statuses, Store, Active);
    map<string, c2pa_validation> Validations;
    map<string, c2pa_validation> Validations_Last;
    for (size_t Pos=0; Pos<Statuses.size(); Pos++)
        if (Statuses[Pos].Source.empty())
            Validations_Last[Statuses[Pos].Manifest].Add(Statuses[Pos]);
        else if (Statuses[Pos].IsKnown || Statuses[Pos].IsFailure) //A recorded failure is not provided by the library, also if it is not known by a signer
            Validations[Statuses[Pos].Manifest].Add(Statuses[Pos]);

    size_t Count=0;
    for (size_t Pos=List.size(); Pos; Pos--)
    {
        json_value_s* Manifest=List[Pos-1];
        string Label=Json_Text(Json_Find(Manifest, "label"));
        if (!Uses.count(Label))
            continue;
        vector<string> Item(History_Max);
        Item[History_Manifest]=Ztring::ToZtring(++Count).To_UTF8();
        Item[History_ManifestID]=Label;

        json_value_s* Signature=Json_Find(Manifest, "signature");
        Item[History_Signer]=C2PA_History_Signer(Signature);
        Item[History_SignatureDate]=C2PA_History_Date(Json_Find(Json_Find(Signature, "timeStampInfo"), "timestamp"));
        c2pa_validation& Validation=Validations[Label];
        Validation.Update(Validations_Last[Label]);
        Item[History_Status]=Uses_Verified.count(Label) || Validation.IsInvalid?Validation.Get():"Not verified";
        if (!Item[History_SignatureDate].empty() && (!Validation.TimeStamp_IsTrusted || Validation.TimeStamp_IsUntrusted))
            Item[History_SignatureDate]+=" (timestamp not trusted)";

        json_value_s* Claim=Json_Find(Manifest, "claim.v2");
        if (!Claim)
            Claim=Json_Find(Manifest, "claim");
        Item[History_Title]=Json_Text(Json_Find(Claim, "dc:title"));
        json_value_s* Generator=Json_Find(Claim, "claim_generator_info");
        if (json_array_element_s* Generator_First=Json_FirstItem(Generator)) //Version 1
            Generator=Generator_First->value;
        Item[History_ClaimGenerator]=C2PA_History_Software(Generator);
        map<string, bool> Gathered;
        for (json_array_element_s* Assertion=Json_FirstItem(Json_Find(Claim, "gathered_assertions")); Assertion; Assertion=Assertion->next)
            Gathered[C2PA_Label(Assertion->value)]=true;

        json_value_s* Assertions=Json_Find(Manifest, "assertions");
        size_t Identity_Count=0;
        for (json_object_element_s* Assertion=Json_First(Assertions); Assertion; Assertion=Assertion->next)
            if (C2PA_LabelIs(Assertion->name, "cawg.identity"))
            {
                C2PA_History_Append(Item[History_Identity], C2PA_History_Identity(Assertion->value), "; ");
                Identity_Count++;
            }
        if (const char* Issue=Identities.Issue(Label, Assertions, Uses[Label]))
            Item[History_Identity]+=string(Identity_Count>1?" (at least one is ":" (")+Issue+')';

        bool HasAction=false;
        for (json_object_element_s* Assertion=Json_First(Assertions); Assertion; Assertion=Assertion->next)
        {
            if (!C2PA_LabelIs(Assertion->name, "c2pa.actions"))
                continue;
            Item[History_AttributedToSigner]=Gathered.count(Assertion->name->string)?"No":"Yes";
            json_value_s* AllActionsIncluded=Json_Find(Assertion->value, "allActionsIncluded");
            Item[History_AllActionsIncluded]=AllActionsIncluded?(AllActionsIncluded->type==json_type_true?"Yes":"No"):"";

            for (json_array_element_s* Action=Json_FirstItem(Json_Find(Assertion->value, "actions")); Action; Action=Action->next)
            {
                static const char* const Ignored_Action[]={"action", "when", "softwareAgent", "description", "digitalSourceType", "parameters", NULL};
                static const char* const Ignored_Parameters[]={"ingredient", "ingredients", NULL};
                json_value_s* Parameters=Json_Find(Action->value, "parameters");

                vector<string> ActionItem=Item;
                ActionItem[History_Action]=Json_Text(Json_Find(Action->value, "action"));
                ActionItem[History_Date]=C2PA_History_Date(Json_Find(Action->value, "when"));
                ActionItem[History_Software]=C2PA_History_Software(Json_Find(Action->value, "softwareAgent"));
                ActionItem[History_Description]=Json_Text(Json_Find(Action->value, "description"));
                map<string, string> Details;
                C2PA_History_Details(Details, Parameters, Ignored_Parameters);
                C2PA_History_Details(Details, Action->value, Ignored_Action);
                for (map<string, string>::const_iterator Detail=Details.begin(); Detail!=Details.end(); ++Detail)
                    C2PA_History_Append(ActionItem[History_Details], Detail->first+": "+Detail->second, "; ");
                string SourceType=Json_Text(Json_Find(Action->value, "digitalSourceType"));
                ActionItem[History_SourceType]=SourceType.substr(SourceType.rfind('/')+1);
                ActionItem[History_Ingredient]=C2PA_History_Ingredient(Assertions, Json_Find(Parameters, "ingredient"));
                for (json_array_element_s* Ingredient=Json_FirstItem(Json_Find(Parameters, "ingredients")); Ingredient; Ingredient=Ingredient->next)
                    C2PA_History_Append(ActionItem[History_Ingredient], C2PA_History_Ingredient(Assertions, Ingredient->value), "; ");
                ToReturn.push_back(ActionItem);
                HasAction=true;
            }
        }
        if (!HasAction)
            ToReturn.push_back(Item);
    }

    return ToReturn;
}

//***************************************************************************
// Signature
//***************************************************************************

//---------------------------------------------------------------------------
//Identifiers of the file before its modification in the list of ingredients, and of its external manifest
static const char* const C2PA_Ingredient_Parent="\"net.mediaarea.source\"";
static const char* const C2PA_Ingredient_Manifest="net.mediaarea.source.c2pa";

//---------------------------------------------------------------------------
//Manifest definition provided by the user, completed with the fields and assertions not provided.
//Assertions about what is done by BWF MetaEdit are attributed to the signer ("created"), the ones provided by the
//user are not ("gathered") except if the user asks for it or if this is the origin of the content (the specification
//does not permit something else)
struct C2PA_Definition
{
    string          Json;
    vector<string>  Labels;             //Assertions which may be in the signed manifest, for the identity
    bool            HasOrigin;          //The user already states how the content starts (created, opened, or parent ingredient)
    bool            HasIngredients;     //The user provides ingredients

    C2PA_Definition() : HasOrigin(false), HasIngredients(false) {}

    //Returns the issue, or an empty string if there is no issue
    //IsConverted: the RF64 or BW64 file is converted to RIFF
    //HasParent: the user declares the file from which the signed file is made
    //Parent_Json: this file, or else the signed file before its modification, as an ingredient. Empty if it is added later by reading the file
    string Parse(const Riff_Handler* Handler, const string& FileName, bool IsConverted, bool HasParent, const string& Parent_Json, const c2pa_operations& Operations)
    {
        string When=C2PA_Now();

        //Conversion only is not a modification of the metadata
        bool IsModified=Operations.IsModified && (!IsConverted || !Operations.Fields.empty() || !Operations.Chunks_Removed.empty());

        //Content provided by the user
        json_document User(Handler->C2PA_SignManifestJson);
        json_value_s* Root=User.Root;
        json_array_s* Assertions=Array_Get(Root, "assertions");
        json_array_s* Ingredients=Array_Get(Root, "ingredients");
        if (!Root || !json_value_as_object(Root) || (!Assertions && Json_Find(Root, "assertions")) || (!Ingredients && Json_Find(Root, "ingredients")))
            return "the signing manifest is not valid (JSON object expected, with lists of assertions and ingredients)";
        vector<json_value_s*> Assertions_List;
        if (Assertions)
            for (json_array_element_s* Element=Assertions->start; Element; Element=Element->next)
                Assertions_List.push_back(Element->value);

        //Action declared by the user
        string Declared_Json;
        string Issue=Declared_Get(Handler, IsModified, When, Declared_Json);
        if (!Issue.empty())
            return Issue;
        json_document Declared(Declared_Json);
        if (Declared.Root)
            Assertions_List.push_back(Declared.Root);

        json_value_s* Origin=NULL; //Actions assertion with the origin of the content
        bool Origin_IsModified=false; //It also describes the modification of the metadata
        bool HasActions=false;
        for (size_t Pos=0; Pos<Assertions_List.size(); Pos++)
        {
            if (Json_Text(Json_Find(Assertions_List[Pos], "label")).compare(0, 12, "c2pa.actions"))
                continue;
            if (Assertions_List[Pos]!=Declared.Root || !Handler->C2PA_SignAction.empty()) //Else this is only a description of what is done
                HasActions=true;
            json_array_s* Actions=Array_Get(Json_Find(Assertions_List[Pos], "data"), "actions");
            if (Actions)
                for (json_array_element_s* Action=Actions->start; Action; Action=Action->next)
                {
                    string Name=Json_Text(Json_Find(Action->value, "action"));
                    if (!Origin && (Name=="c2pa.created" || Name=="c2pa.opened"))
                        Origin=Assertions_List[Pos];
                    if (Origin==Assertions_List[Pos] && Name=="c2pa.edited.metadata")
                        Origin_IsModified=true;
                }
        }
        HasOrigin=Origin;
        string Ingredients_List;
        if (Ingredients)
            for (json_array_element_s* Element=Ingredients->start; Element; Element=Element->next)
            {
                HasIngredients=true;
                if (Json_Text(Json_Find(Element->value, "relationship"))=="parentOf")
                    HasOrigin=true;
                Ingredients_List+=Json_Write(Element->value)+',';
            }
        if (HasOrigin && HasParent)
            return "the origin of the content is stated twice, by the parent file and by the signing manifest or the declared action";
        if (HasParent && !HasActions)
            return "there is a parent file without declared action (see --C2PA-Sign-Action=, e.g. c2pa.transcoded)";

        //Actions done by BWF MetaEdit, each one being preceded by a comma
        string Parent=string("\"ingredientIds\":[")+C2PA_Ingredient_Parent+']';
        string AudioMD5;
        if (!Operations.AudioMD5.empty())
        {
            AudioMD5+=','+C2PA_Parameter("audioDataMD5", '"'+Json_EscapeString(Operations.AudioMD5)+'"');
            if (Operations.AudioMD5_IsStored)
                AudioMD5+=','+C2PA_Parameter("audioDataMD5Verified", Operations.AudioMD5_IsVerified?"true":"false");
        }
        string Done;
        if (IsConverted)
            Done+=','+C2PA_Action("c2pa.repackaged", When, HasOrigin || HasParent?string():Parent);
        if (IsModified && !Origin_IsModified)
        {
            string Parameters=C2PA_Parameter("audioDataModified", "false"); //Audio is never modified by BWF MetaEdit
            if (HasOrigin || HasParent)
                Parameters+=AudioMD5;
            if (!Operations.Fields.empty())
                Parameters+=','+C2PA_Parameter("modifiedFields", Operations.Fields);
            if (!Operations.Chunks_Removed.empty())
                Parameters+=','+C2PA_Parameter("removedChunks", Operations.Chunks_Removed);
            Done+=','+C2PA_Action("c2pa.edited.metadata", When, Parameters);
        }

        //Assertions
        string List;
        if (!HasOrigin)
        {
            List+="{\"label\":\"c2pa.actions.v2\",\"created\":true,\"data\":{\"allActionsIncluded\":";
            List+=HasActions?"false":"true"; //We do not know if the list from the user is complete
            List+=",\"actions\":["+C2PA_Action("c2pa.opened", When, HasParent?Parent:Parent+AudioMD5)+Done+"]}}";
        }
        for (size_t Pos=0; Pos<Assertions_List.size(); Pos++)
            List+=(List.empty()?"":",")+(Assertions_List[Pos]==Origin?Origin_Get(Origin, Done):Json_Write(Assertions_List[Pos]));
        if (!Operations.Metadata.empty())
            List+=(List.empty()?"":",")+Metadata_Get(Operations.Metadata);

        //Rewriting the object
        json_fields Fields;
        if (!List.empty())
            Fields.push_back(make_pair(string("assertions"), '['+List+']'));
        if (!HasOrigin && !Parent_Json.empty())
            Fields.push_back(make_pair(string("ingredients"), '['+Ingredients_List+Parent_Json+']'));
        Fields.push_back(make_pair(string("claim_generator_info"), GeneratorInfo_Get(Root)));
        if (!Json_Find(Root, "title"))
            Fields.push_back(make_pair(string("title"), '"'+Json_EscapeString(C2PA_BaseFileName(FileName))+'"'));
        if (!Json_Find(Root, "format"))
            Fields.push_back(make_pair(string("format"), string("\"audio/x-wav\"")));
        if (!Handler->C2PA_SignHash.empty() && !Json_Find(Root, "hash_alg"))
        {
            string Hash=Ztring().From_UTF8(Handler->C2PA_SignHash).MakeLowerCase().To_UTF8();
            if (Hash!="sha256" && Hash!="sha384" && Hash!="sha512")
                return "the hash algorithm "+Handler->C2PA_SignHash+" is unknown, expected sha256, sha384 or sha512";
            Fields.push_back(make_pair(string("hash_alg"), '"'+Hash+'"'));
        }
        Json=Json_Write(Root, Fields);
        Labels_Set();

        return string();
    }

    //File from which the signed file is made, as an ingredient
    //ValidationResults: result of the verification of its external manifest if there is one, JSON content
    static string Parent_Get(const string& FileName, const string& ValidationResults=string())
    {
        return string("{\"label\":")+C2PA_Ingredient_Parent+",\"relationship\":\"parentOf\",\"format\":\"audio/wav\",\"title\":\""+Json_EscapeString(C2PA_BaseFileName(FileName))+'"'
              +(ValidationResults.empty()?string():string(",\"manifest_data\":{\"format\":\"application/c2pa\",\"identifier\":\"")+C2PA_Ingredient_Manifest+"\"},\"validation_results\":"+ValidationResults)
              +'}';
    }

private:
    //Several assertions with the same label have a number, actions and ingredients are converted to the last version by the library
    void Labels_Set()
    {
        static const char* const Actions="c2pa.actions.v2";
        static const char* const Ingredient="c2pa.ingredient.v3";
        json_document Document(Json);
        map<string, size_t> Counts;
        Counts[Ingredient]=1; //It may be added later
        for (json_array_element_s* Item=Json_FirstItem(Json_Find(Document.Root, "ingredients")); Item; Item=Item->next)
            Counts[Ingredient]++;
        for (json_array_element_s* Item=Json_FirstItem(Json_Find(Document.Root, "assertions")); Item; Item=Item->next)
        {
            string Label=Json_Text(Json_Find(Item->value, "label"));
            Counts[Label.compare(0, 12, Actions, 12)?Label:Actions]++;
        }
        for (map<string, size_t>::const_iterator Count=Counts.begin(); Count!=Counts.end(); ++Count)
            for (size_t Pos=0; Pos<Count->second; Pos++)
                Labels.push_back(Pos?(Count->first+"__"+Ztring::ToZtring(Pos).To_UTF8()):Count->first);
    }

    static json_array_s* Array_Get(json_value_s* Value, const char* Name)
    {
        json_value_s* Array=Json_Find(Value, Name);
        return Array?json_value_as_array(Array):NULL;
    }

    //Origin of the content declared by the user, completed with the actions done by BWF MetaEdit
    static string Origin_Get(json_value_s* Assertion, const string& Done)
    {
        json_value_s* Data=Json_Find(Assertion, "data");
        json_fields Data_Fields;
        if (!Done.empty())
        {
            string Actions=Json_Write(Json_Find(Data, "actions"));
            Data_Fields.push_back(make_pair(string("actions"), Actions.substr(0, Actions.size()-1)+Done+']'));
        }
        if (!Json_Find(Data, "allActionsIncluded"))
            Data_Fields.push_back(make_pair(string("allActionsIncluded"), string("false")));

        json_fields Fields;
        if (!Json_Find(Assertion, "created"))
            Fields.push_back(make_pair(string("created"), string("true")));
        Fields.push_back(make_pair(string("data"), Json_Write(Data, Data_Fields)));
        return Json_Write(Assertion, Fields);
    }

    //Action declared by the user. Without action, the description is about the modification of the metadata
    //Returns the issue, or an empty string if there is no issue
    static string Declared_Get(const Riff_Handler* Handler, bool IsModified, const string& When, string& Json)
    {
        if (Handler->C2PA_SignAction.empty() && Handler->C2PA_SignSourceType.empty() && Handler->C2PA_SignDescription.empty())
            return string();

        string SourceType=C2PA_SourceType(Handler->C2PA_SignSourceType);
        if (!Handler->C2PA_SignSourceType.empty() && SourceType.empty())
            return "the digital source type "+Handler->C2PA_SignSourceType+" is unknown, expected an IPTC code (e.g. digitalCapture, humanEdits, algorithmicallyEnhanced) or a URL";
        if (!Handler->C2PA_SignAction.empty())
        {
            string Issue=C2PA_Action_Check(Handler->C2PA_SignAction, SourceType);
            if (!Issue.empty())
                return Issue;
        }
        else if (!SourceType.empty())
            return "there is a digital source type without declared action (see --C2PA-Sign-Action=)";
        else if (!IsModified)
            return "there is a description without declared action (see --C2PA-Sign-Action=), and the metadata is not modified";

        Json="{\"label\":\"c2pa.actions.v2\",\"data\":{\"allActionsIncluded\":false,\"actions\":[{\"action\":";
        if (Handler->C2PA_SignAction.empty())
            Json+="\"c2pa.edited.metadata\",\"when\":\""+When+'"';
        else
            Json+='"'+Json_EscapeString(Handler->C2PA_SignAction)+'"'; //We do not know when it was done
        if (!SourceType.empty())
            Json+=",\"digitalSourceType\":\""+Json_EscapeString(SourceType)+'"';
        if (!Handler->C2PA_SignDescription.empty())
            Json+=",\"description\":\""+Json_EscapeString(Handler->C2PA_SignDescription)+'"';
        Json+="}]}}";
        return string();
    }

    static string GeneratorInfo_Get(json_value_s* Root)
    {
        json_fields SpecVersion(1, make_pair(string("specVersion"), string(C2PA_SpecVersion)));

        json_value_s* Value=Json_Find(Root, "claim_generator_info");
        if (!Value)
            return "[{"+C2PA_SoftwareAgent()+",\"specVersion\":"+C2PA_SpecVersion+"}]";
        json_array_s* Array=json_value_as_array(Value);
        if (!Array || !Array->start || Json_Find(Array->start->value, "specVersion"))
            return Json_Write(Value);
        string ToReturn='['+Json_Write(Array->start->value, SpecVersion);
        for (json_array_element_s* Element=Array->start->next; Element; Element=Element->next)
            ToReturn+=','+Json_Write(Element->value);
        return ToReturn+']';
    }

    static string Metadata_Get(const vector<pair<string, string> >& Metadata)
    {
        string ToReturn="{\"label\":\"cawg.metadata\",\"data\":{\"@context\":{"
                        "\"bext\":\"http://ns.adobe.com/bwf/bext/1.0/\","
                        "\"dc\":\"http://purl.org/dc/elements/1.1/\","
                        "\"xmp\":\"http://ns.adobe.com/xap/1.0/\","
                        "\"xmpDM\":\"http://ns.adobe.com/xmp/1.0/DynamicMedia/\"}";
        for (size_t Pos=0; Pos<Metadata.size(); Pos++)
            ToReturn+=",\""+Metadata[Pos].first+"\":\""+Json_EscapeString(Metadata[Pos].second)+'"';
        return ToReturn+"}}";
    }
};

//---------------------------------------------------------------------------
static C2paBuilder* C2PA_BuilderNew(C2paContext* Context, const string& Json)
{
    C2paBuilder* Builder=c2pa_builder_from_context(Context);
    return Builder?c2pa_builder_with_definition(Builder, Json.c_str()):NULL;
}

//---------------------------------------------------------------------------
static int64_t C2PA_BuilderSign(C2paBuilder* Builder, C2paSigner* Signer, C2paStream* Source, C2paStream* Dest)
{
    const unsigned char* ManifestBytes=NULL;
    int64_t Result=(Source && Dest)?c2pa_builder_sign(Builder, "audio/wav", Source, Dest, Signer, &ManifestBytes):-1;
    if (ManifestBytes)
        c2pa_free(ManifestBytes);
    if (Source)
        c2pa_release_stream(Source);
    if (Dest)
        c2pa_release_stream(Dest);
    return Result;
}

//---------------------------------------------------------------------------
//Runs a command line with the shell of the system, for getting the signature of the data sent to its standard input
//Returns the issue, or an empty string if there is no issue
static string C2PA_CommandRun(const string& Command, const string& Input, string& Output)
{
    static const size_t Output_Size_Max=0x10000; //Far more than what is expected
    static const char* const Issue="unable to run the signing command";
    char Buffer[0x1000];
    int Status=-1;

    #if defined(_WIN32) || defined(WIN32)
    SECURITY_ATTRIBUTES Attributes={sizeof(SECURITY_ATTRIBUTES), NULL, TRUE};
    HANDLE Input_Read, Input_Write, Output_Read, Output_Write;
    if (!CreatePipe(&Input_Read, &Input_Write, &Attributes, (DWORD)Input.size()+1)) //All the input is in the buffer, so there is no deadlock if the command does not read it
        return Issue;
    if (!CreatePipe(&Output_Read, &Output_Write, &Attributes, 0))
    {
        CloseHandle(Input_Read);
        CloseHandle(Input_Write);
        return Issue;
    }
    SetHandleInformation(Input_Write, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(Output_Read, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW Info;
    memset(&Info, 0, sizeof(Info));
    Info.cb=sizeof(Info);
    Info.dwFlags=STARTF_USESTDHANDLES;
    Info.hStdInput=Input_Read;
    Info.hStdOutput=Output_Write;
    Info.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION Process;
    wstring CommandLine=L"cmd.exe /S /C \""+Ztring().From_UTF8(Command).To_Unicode()+L'"';
    BOOL IsOk=CreateProcessW(NULL, &CommandLine[0], NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &Info, &Process);
    CloseHandle(Input_Read);
    CloseHandle(Output_Write);
    DWORD Size;
    if (IsOk)
        WriteFile(Input_Write, Input.data(), (DWORD)Input.size(), &Size, NULL); //If it fails, there is no valid signature
    CloseHandle(Input_Write);
    while (IsOk && Output.size()<Output_Size_Max && ReadFile(Output_Read, Buffer, sizeof(Buffer), &Size, NULL) && Size)
        Output.append(Buffer, Size);
    CloseHandle(Output_Read);
    if (IsOk)
    {
        DWORD Code;
        WaitForSingleObject(Process.hProcess, INFINITE);
        if (GetExitCodeProcess(Process.hProcess, &Code))
            Status=(int)Code;
        CloseHandle(Process.hThread);
        CloseHandle(Process.hProcess);
    }
    #else
    FILE* Input_File=tmpfile(); //Not a pipe, so there is no deadlock if the command does not read it
    int Output_Pipe[2];
    if (!Input_File || fwrite(Input.data(), 1, Input.size(), Input_File)!=Input.size() || fflush(Input_File) || lseek(fileno(Input_File), 0, SEEK_SET) || pipe(Output_Pipe))
    {
        if (Input_File)
            fclose(Input_File);
        return Issue;
    }

    pid_t Process=fork();
    if (!Process)
    {
        if (dup2(fileno(Input_File), STDIN_FILENO)<0 || dup2(Output_Pipe[1], STDOUT_FILENO)<0)
            _exit(127);
        close(Output_Pipe[0]);
        close(Output_Pipe[1]);
        execl("/bin/sh", "sh", "-c", Command.c_str(), (char*)NULL);
        _exit(127);
    }
    fclose(Input_File);
    close(Output_Pipe[1]);
    while (Process>0 && Output.size()<Output_Size_Max)
    {
        ssize_t Size=read(Output_Pipe[0], Buffer, sizeof(Buffer));
        if (Size>0)
            Output.append(Buffer, Size);
        else if (!Size || errno!=EINTR)
            break;
    }
    close(Output_Pipe[0]);
    if (Process>0)
    {
        int Info=0;
        pid_t Result;
        do
            Result=waitpid(Process, &Info, 0);
        while (Result<0 && errno==EINTR);
        if (Result==Process && WIFEXITED(Info))
            Status=WEXITSTATUS(Info);
    }
    #endif

    if (Status<0)
        return Issue;
    if (Status)
        return "the signing command failed (exit code "+Ztring::ToZtring(Status).To_UTF8()+")";
    if (Output.empty())
        return "the signing command does not provide a signature";
    return string();
}

//---------------------------------------------------------------------------
static intptr_t C2PA_CommandCallback(const void* Command, const unsigned char* Data, uintptr_t Size, unsigned char* Signature, uintptr_t Signature_Size_Max)
{
    string Output;
    C2PA_CommandIssue=C2PA_CommandRun(*(const string*)Command, string((const char*)Data, Size), Output);
    if (C2PA_CommandIssue.empty() && Output.size()>Signature_Size_Max)
        C2PA_CommandIssue="the signing command provides something else than a signature";
    if (!C2PA_CommandIssue.empty())
        return -1;
    memcpy(Signature, Output.data(), Output.size());
    return (intptr_t)Output.size();
}

//---------------------------------------------------------------------------
//Command: it is used by the signer, so it must not be deleted before the signer
static C2paSigner* C2PA_SignerNew(const string& Certificate, const string& PrivateKey, const string& Command, const string& Algorithm, const string& TA_URL)
{
    if (!Command.empty())
    {
        static const struct
        {
            const char*     Name;
            C2paSigningAlg  Value;
        }
        Algorithms[]=
        {
            {"es256",   Es256},
            {"es384",   Es384},
            {"es512",   Es512},
            {"ps256",   Ps256},
            {"ps384",   Ps384},
            {"ps512",   Ps512},
            {"ed25519", Ed25519},
        };
        string Name=Ztring().From_UTF8(Algorithm).MakeLowerCase().To_UTF8();
        for (size_t Pos=0; Pos<sizeof(Algorithms)/sizeof(*Algorithms); Pos++)
            if (Name==Algorithms[Pos].Name)
                return c2pa_signer_create(&Command, C2PA_CommandCallback, Algorithms[Pos].Value, Certificate.c_str(), TA_URL.empty()?NULL:TA_URL.c_str());
        C2PA_CommandIssue="unknown algorithm "+Algorithm;
        return NULL;
    }

    C2paSignerInfo SignerInfo;
    SignerInfo.alg=Algorithm.c_str();
    SignerInfo.sign_cert=Certificate.c_str();
    SignerInfo.private_key=PrivateKey.c_str();
    SignerInfo.ta_url=TA_URL.empty()?NULL:TA_URL.c_str();
    return c2pa_signer_from_info(&SignerInfo);
}

//---------------------------------------------------------------------------
//Labels: assertions confirmed by the person or the organization whose identity is added, if there is one
static C2paSigner* C2PA_SignerNew(const Riff_Handler* Handler, const string& TA_URL, const vector<string>& Labels)
{
    C2paSigner* Signer=C2PA_SignerNew(Handler->C2PA_SignCertificate, Handler->C2PA_SignPrivateKey, Handler->C2PA_SignCommand, Handler->C2PA_SignAlgorithm, TA_URL);
    if (!Signer || Handler->C2PA_SignIdentityCertificate.empty())
        return Signer;

    //The timestamp of the manifest is also valid for the identity
    C2paSigner* Identity=C2PA_SignerNew(Handler->C2PA_SignIdentityCertificate, Handler->C2PA_SignIdentityPrivateKey, Handler->C2PA_SignIdentityCommand, Handler->C2PA_SignIdentityAlgorithm, string());
    if (!Identity)
    {
        c2pa_free(Signer);
        return NULL;
    }
    vector<const char*> Assertions;
    for (size_t Pos=0; Pos<Labels.size(); Pos++)
        Assertions.push_back(Labels[Pos].c_str());
    Assertions.push_back(NULL);
    string Role=C2PA_IdentityRole(Handler->C2PA_SignIdentityRole);
    const char* Roles[]={Role.empty()?NULL:Role.c_str(), NULL};
    return c2pa_identity_signer_create(Signer, Identity, &Assertions[0], Roles); //Both signers belong to the returned one
}

//---------------------------------------------------------------------------
//Verifies a file. The stream is released
//Returns the result (JSON content), or an empty string if there is an issue
static string C2PA_VerificationGet(Riff_Handler* Handler, C2paStream* Stream, const string& ExternalData, string& Issue)
{
    string ToReturn;
    C2paContext* Context=C2PA_ContextNew(Handler);
    C2paReader* Reader=(Context && Stream)?C2PA_ReaderNew(Context, Stream, ExternalData):NULL;
    if (Reader)
    {
        char* Json=c2pa_reader_detailed_json(Reader);
        if (Json)
        {
            ToReturn=Json;
            c2pa_free(Json);
        }
        c2pa_free(Reader);
    }
    if (ToReturn.empty())
        Issue=C2PA_LastError();
    if (Stream)
        c2pa_release_stream(Stream);
    if (Context)
        c2pa_free(Context);
    return ToReturn;
}

//---------------------------------------------------------------------------
//Checks the identity in a signed file, the library does not check it when signing
//Returns the issue, or an empty string if there is no issue
static string C2PA_IdentityCheck(Riff_Handler* Handler, C2paStream* Stream)
{
    string Issue;
    json_document Document(C2PA_VerificationGet(Handler, Stream, string(), Issue));
    if (!Issue.empty())
        return Issue;
    string Manifest=Json_Text(Json_Find(Document.Root, "active_manifest"));
    json_value_s* Results=Json_Find(Json_Find(Document.Root, "validation_results"), "activeManifest");
    for (json_array_element_s* Item=Json_FirstItem(Json_Find(Results, "failure")); Item; Item=Item->next)
    {
        string Code=Json_Text(Json_Find(Item->value, "code"));
        if (C2PA_IsIdentity(Code, Item->value) && C2PA_ManifestLabel(Item->value)==Manifest && Code.substr(Code.rfind('.')+1)!="untrusted") //The trust list may be not provided
            return "the identity is not valid, "+Json_Text(Json_Find(Item->value, "explanation"));
    }
    c2pa_identities Identities;
    Identities.AddAll(Results);
    const char* Identity_Issue=Identities.Issue(Manifest, Json_Find(Json_Find(Json_Find(Document.Root, "manifests"), Manifest.c_str()), "assertion_store"), 1);
    if (!Identities.Manifests.count(Manifest) || (Identity_Issue && !strcmp(Identity_Issue, "not valid")))
        return "the identity is not valid, its certificate and its private key do not correspond or are not usable";
    return string();
}

//---------------------------------------------------------------------------
//Signs a small WAV file in memory, for checking the certificates, the private keys and the content of the manifest.
//The timestamp authority is not requested, in order to not have 2 requests per file
//Returns the issue, or an empty string if there is no issue
static string C2PA_SignTrial(Riff_Handler* Handler, C2paBuilder* Builder, const vector<string>& Labels)
{
    static const unsigned char Wav[]=
    {
        'R', 'I', 'F', 'F', 0x26, 0, 0, 0, 'W', 'A', 'V', 'E',
        'f', 'm', 't', ' ', 0x10, 0, 0, 0, 1, 0, 1, 0, 0x80, 0xBB, 0, 0, 0, 0x77, 1, 0, 2, 0, 0x10, 0,
        'd', 'a', 't', 'a', 2, 0, 0, 0, 0, 0,
    };
    C2PA_MemoryStreamContext Source, Dest;
    Source.Data.assign((const char*)Wav, sizeof(Wav));
    Source.Pos=0;
    Dest.Pos=0;

    C2paSigner* Signer=C2PA_SignerNew(Handler, string(), Labels);
    if (!Signer)
        return C2PA_LastError();
    int64_t Result=C2PA_BuilderSign(Builder, Signer,
        c2pa_create_stream(reinterpret_cast<StreamContext*>(&Source), C2PA_MemoryReadCallback, C2PA_MemorySeekCallback, C2PA_MemoryWriteCallback, C2PA_MemoryFlushCallback),
        c2pa_create_stream(reinterpret_cast<StreamContext*>(&Dest), C2PA_MemoryReadCallback, C2PA_MemorySeekCallback, C2PA_MemoryWriteCallback, C2PA_MemoryFlushCallback));
    string Issue=Result<0?C2PA_LastError():string();
    c2pa_free(Signer);
    if (Result<0 || Handler->C2PA_SignIdentityCertificate.empty())
        return Issue;
    Dest.Pos=0;
    return C2PA_IdentityCheck(Handler, c2pa_create_stream(reinterpret_cast<StreamContext*>(&Dest), C2PA_MemoryReadCallback, C2PA_MemorySeekCallback, NULL, NULL));
}

//---------------------------------------------------------------------------
//Reads and verifies the external manifest of a file before its modification
//Returns the issue, or an empty string if there is no issue
static string C2PA_ExternalGet(Riff_Handler* Handler, Riff_Base::global* Global, C2PA_FileStreamContext& Source, string& Data, string& ValidationResults)
{
    string Name=Global->C2PA->File_Name.To_UTF8();
    if (!C2PA_FileRead(Global->C2PA->File_Name, Data))
        return "unable to read the external manifest "+Name;

    string Error;
    json_document Document(C2PA_VerificationGet(Handler, c2pa_create_stream(reinterpret_cast<StreamContext*>(&Source), C2PA_ReadCallback, C2PA_SeekCallback, NULL, NULL), Data, Error));
    rewind(Source.F);
    json_value_s* Results=Json_Find(Document.Root, "validation_results");
    if (!Results)
        return "unable to read the external manifest "+Name+": "+Error;
    ValidationResults=Json_Write(Results);

    //If it does not match, this is either because the file was modified since its signature, and this is kept in the
    //history, or because this is the manifest of another file having the same name with another extension
    if (ValidationResults.find("\"assertion.dataHash.mismatch\"")!=string::npos)
    {
        json_value_s* Manifest=Json_Find(Json_Find(Document.Root, "manifests"), Json_Text(Json_Find(Document.Root, "active_manifest")).c_str());
        if (Json_Text(Json_Find(Json_Find(Manifest, "claim"), "dc:title"))!=C2PA_BaseFileName(Global->File_Name.To_UTF8()))
            return "the external manifest "+Name+" does not match the file, it may be the one of another file, it must be moved or deleted before signing";
    }

    return string();
}

//---------------------------------------------------------------------------
//Replaces a file by the new one. The first attempt replaces it in one operation where the system permits it, else
//(e.g. Windows) the original file must be deleted first
//Returns the issue, or an empty string if there is no issue
static string C2PA_FileReplace(const Ztring& Name_New, const Ztring& Name)
{
    if (File::Move(Name_New, Name))
        return string();
    if (File::Exists(Name) && !File::Delete(Name))
    {
        File::Delete(Name_New);
        return "unable to replace "+Name.To_UTF8()+" with the signed file";
    }
    if (!File::Move(Name_New, Name))
        return "unable to rename the signed file, it is available as "+Name_New.To_UTF8();
    return string();
}

//***************************************************************************
// Signing
//***************************************************************************

//---------------------------------------------------------------------------
C2PA_Signing::C2PA_Signing()
: IsModified(false), KeepHistory(false), Context(NULL), Signer(NULL), Builder(NULL)
{
}

//---------------------------------------------------------------------------
C2PA_Signing::~C2PA_Signing()
{
    if (Builder)
        c2pa_free(Builder);
    if (Signer)
        c2pa_free(Signer);
    if (Context)
        c2pa_free(Context);
}

//---------------------------------------------------------------------------
bool C2PA_Signing::Prepare(Riff_Handler* Handler, Riff_Base::global* Global, Riff_Base::global* Parent, const c2pa_operations& Operations)
{
    if (!C2PA_Available())
    {
        C2PA_Error(Handler, Global, "C2PA signing, the C2PA library is not available");
        return false;
    }
    if (Handler->C2PA_SignAlgorithm.empty() || Handler->C2PA_SignCertificate.empty() || (Handler->C2PA_SignPrivateKey.empty() && Handler->C2PA_SignCommand.empty()))
    {
        C2PA_Error(Handler, Global, "C2PA signing, missing algorithm, certificate or private key (see --C2PA-Sign-Algorithm=, --C2PA-Sign-Certificate=, and --C2PA-Sign-Key= or --C2PA-Sign-Command=)");
        return false;
    }
    bool HasIdentityKey=!Handler->C2PA_SignIdentityPrivateKey.empty() || !Handler->C2PA_SignIdentityCommand.empty();
    if (Handler->C2PA_SignIdentityCertificate.empty()?(HasIdentityKey || !Handler->C2PA_SignIdentityRole.empty()):(!HasIdentityKey || Handler->C2PA_SignIdentityAlgorithm.empty()))
    {
        C2PA_Error(Handler, Global, "C2PA signing, missing algorithm, certificate or private key of the identity (see --C2PA-Sign-Identity-Algorithm=, --C2PA-Sign-Identity-Certificate=, and --C2PA-Sign-Identity-Key= or --C2PA-Sign-Identity-Command=)");
        return false;
    }
    if (!Handler->C2PA_SignIdentityRole.empty() && C2PA_IdentityRole(Handler->C2PA_SignIdentityRole).empty())
    {
        C2PA_Error(Handler, Global, "C2PA signing, the role "+Handler->C2PA_SignIdentityRole+" of the identity is unknown, expected creator, contributor, editor, producer, publisher, sponsor, translator, or a specific name starting with an Internet domain name (e.g. org.example.archive)");
        return false;
    }

    //File format, RF64 and BW64 files are accepted here only if they are converted to RIFF or with an external manifest
    C2PA_FileStreamContext Source;
    Source.F=C2PA_FileOpen(Global->File_Name, false);
    if (!Source.F)
    {
        C2PA_Error(Handler, Global, "C2PA signing, unable to open the file");
        return false;
    }
    bool IsRiff=C2PA_IsRiff(Source.F);
    if (Global->ds64 && !Handler->C2PA_SignSidecar)
    {
        fclose(Source.F);
        C2PA_Error(Handler, Global, "C2PA signing, RF64 and BW64 files are not supported by the C2PA library, except with an external manifest (see --C2PA-Sign-Sidecar)");
        return false;
    }

    //External manifest. If there is also a manifest in the file, only the one in the file is used
    bool IsExternal=Global->C2PA && !Global->C2PA->File_Name.empty();
    if (Handler->C2PA_SignSidecar && Global->C2PA && !IsExternal && find(Operations.Chunks_Removed.begin(), Operations.Chunks_Removed.end(), "C2PA")==Operations.Chunks_Removed.end())
    {
        fclose(Source.F);
        C2PA_Error(Handler, Global, "C2PA signing, there is already a manifest in the file, an external manifest would not be used (see --remove-chunks=C2PA for replacing the manifest in the file)");
        return false;
    }
    if (Handler->C2PA_SignSidecar)
    {
        Ztring ExternalName=File_C2PAName(Global->File_Name);
        string ExternalIssue;
        if (!IsExternal && File::Exists(ExternalName))
            ExternalIssue=" already exists and is not the one of this file, it must be moved or deleted before signing";
        else if (IsExternal && !File().Open(ExternalName, File::Access_Write))
            ExternalIssue=" is read only";
        if (!ExternalIssue.empty())
        {
            fclose(Source.F);
            C2PA_Error(Handler, Global, "C2PA signing, the external manifest "+ExternalName.To_UTF8()+ExternalIssue);
            return false;
        }
    }
    string External_Issue, External_Data, External_Results;
    if (IsExternal)
        External_Issue=C2PA_ExternalGet(Handler, Global, Source, External_Data, External_Results);
    bool IsConverted=!IsRiff && !Global->ds64;

    //Origin of the signed file: the one declared by the user, else the file itself before its modification
    Riff_Base::global* Origin=Parent?Parent:Global;
    string Origin_FileName=Origin->File_Name.To_UTF8();
    if (Parent)
    {
        fclose(Source.F);
        Source.F=C2PA_FileOpen(Parent->File_Name, false);
        if (!Source.F)
        {
            C2PA_Error(Handler, Global, "C2PA signing, unable to open "+Origin_FileName);
            return false;
        }
        IsRiff=C2PA_IsRiff(Source.F);
        IsExternal=Parent->C2PA && !Parent->C2PA->File_Name.empty();
        External_Data.clear();
        External_Results.clear();
        if (!Handler->C2PA_SignSidecar)
            External_Issue.clear(); //The external manifest of the signed file is neither used nor replaced
        if (IsExternal && External_Issue.empty())
            External_Issue=C2PA_ExternalGet(Handler, Parent, Source, External_Data, External_Results);
    }

    string Parent_Json;
    if (IsExternal || !IsRiff)
        Parent_Json=C2PA_Definition::Parent_Get(Origin_FileName, External_Results);
    C2PA_Definition Definition;
    string Issue=Definition.Parse(Handler, Global->File_Name.To_UTF8(), IsConverted, Parent!=NULL, Parent_Json, Operations);
    if (Issue.empty() && (!Definition.HasOrigin || Handler->C2PA_SignSidecar)) //Else the external manifest is neither used nor replaced
        Issue=External_Issue;
    if (!Issue.empty())
    {
        fclose(Source.F);
        C2PA_Error(Handler, Global, "C2PA signing, "+Issue);
        return false;
    }

    //The file before its modification is the source of the signed one, with its manifest (history) if there is one,
    //except if the user states something else
    IsModified=Operations.IsModified;
    KeepHistory=Origin->C2PA && !Definition.HasOrigin;
    if (Global->C2PA && (Definition.HasOrigin || Parent))
        C2PA_Warning(Handler, Global, "C2PA signing, the history of the existing manifest is not kept because another origin of the content is stated");

    Signer=C2PA_SignerNew(Handler, Handler->C2PA_SignTA_URL, Definition.Labels);
    bool HasSigner=Signer!=NULL;
    if (HasSigner)
    {
        Context=C2PA_ContextNew(Handler, !Definition.HasIngredients, Handler->C2PA_SignSidecar?Signer:NULL);
        if (Handler->C2PA_SignSidecar)
            Signer=NULL; //It belongs to the context
    }
    if (!Context)
    {
        fclose(Source.F);
        C2PA_Error(Handler, Global, "C2PA signing, unable to "+string(HasSigner?"configure the C2PA library: ":"create the signer: ")+C2PA_LastError());
        return false;
    }

    Builder=C2PA_BuilderNew(Context, Definition.Json);
    bool IsOk=Builder!=NULL;
    if (IsOk && !Definition.HasOrigin && (IsExternal || IsRiff))
    {
        C2PA_MemoryStreamContext Memory;
        Memory.Data.swap(External_Data);
        Memory.Pos=0;
        C2paStream* Stream=IsExternal?c2pa_create_stream(reinterpret_cast<StreamContext*>(&Memory), C2PA_MemoryReadCallback, C2PA_MemorySeekCallback, NULL, NULL)
                                     :c2pa_create_stream(reinterpret_cast<StreamContext*>(&Source), C2PA_ReadCallback, C2PA_SeekCallback, NULL, NULL);
        if (!Stream)
            IsOk=false;
        else if (IsExternal)
            IsOk=c2pa_builder_add_resource(Builder, C2PA_Ingredient_Manifest, Stream)==0;
        else
            IsOk=c2pa_builder_add_ingredient_from_stream(Builder, C2PA_Definition::Parent_Get(Origin_FileName).c_str(), "audio/wav", Stream)==0;
        if (Stream)
            c2pa_release_stream(Stream);
    }
    fclose(Source.F);
    if (!IsOk)
    {
        C2PA_Error(Handler, Global, "C2PA signing, unable to "+string(KeepHistory?"keep the history of the existing manifest":"create the manifest")+", the file is not modified: "+C2PA_LastError());
        return false;
    }

    //Without other modifications there is no need of a trial, the file is replaced only if signing is successful,
    //except for the identity which must be checked
    Issue=IsModified || !Handler->C2PA_SignIdentityCertificate.empty()?C2PA_SignTrial(Handler, Builder, Definition.Labels):string();
    if (!Issue.empty())
    {
        C2PA_Error(Handler, Global, Failure_Get(false, Issue));
        return false;
    }

    return true;
}

//---------------------------------------------------------------------------
string C2PA_Signing::Failure_Get(bool IsWritten, const string& Error) const
{
    return string("C2PA signing failed, the file is ")+(IsWritten?"modified but not signed":"not modified")+": "+Error
          +(!IsWritten && KeepHistory?" (if the existing manifest is damaged, it can be replaced by using a signing manifest with a c2pa.created or c2pa.opened action)":"");
}

//---------------------------------------------------------------------------
bool C2PA_Signing::Sign(Riff_Handler* Handler, Riff_Base::global* Global)
{
    if (Handler->C2PA_SignSidecar)
        return Sign_Sidecar(Handler, Global);

    //Signing the just-written and closed file into a new temporary file
    Ztring RealName=File_RealName(Global->File_Name);
    Ztring TempFileName=RealName+__T(".c2pasign.tmp");
    C2PA_FileStreamContext Source, Dest;
    Source.F=C2PA_FileOpen(Global->File_Name, false);
    if (!Source.F)
    {
        C2PA_Error(Handler, Global, "C2PA signing, unable to open the file");
        return false;
    }
    if (!C2PA_IsRiff(Source.F)) //The file may have been converted to RF64 or BW64 by the previous write
    {
        fclose(Source.F);
        C2PA_Error(Handler, Global, "C2PA signing, RF64 and BW64 files are not supported by the C2PA library, except with an external manifest (see --C2PA-Sign-Sidecar)");
        return false;
    }
    Dest.F=C2PA_FileOpen(TempFileName, true);
    if (!Dest.F)
    {
        fclose(Source.F);
        C2PA_Error(Handler, Global, "C2PA signing, unable to create the temporary file");
        return false;
    }
    File_CopyAttributes(RealName, TempFileName);

    int64_t Result=C2PA_BuilderSign(Builder, Signer,
        c2pa_create_stream(reinterpret_cast<StreamContext*>(&Source), C2PA_ReadCallback, C2PA_SeekCallback, NULL, NULL),
        c2pa_create_stream(reinterpret_cast<StreamContext*>(&Dest), C2PA_ReadCallback, C2PA_SeekCallback, C2PA_WriteCallback, C2PA_FlushCallback));
    string Error=Result<0?C2PA_LastError():string();
    fclose(Source.F);
    if (fclose(Dest.F) && Result>=0) //Remaining buffered data is written here, this may fail (e.g. disk full)
    {
        Result=-1;
        Error="unable to write the signed file";
    }
    if (Result<0)
    {
        File::Delete(TempFileName);
        C2PA_Error(Handler, Global, Failure_Get(IsModified, Error));
        return false;
    }

    //Replacing the original file with the signed one
    string Issue=C2PA_FileReplace(TempFileName, RealName);
    if (!Issue.empty())
    {
        C2PA_Error(Handler, Global, "C2PA signing, "+Issue);
        return false;
    }

    Handler->Information<<Global->File_Name.To_UTF8()<<": C2PA, signed"<<endl;
    Handler->PerFile_Information<<"C2PA, signed"<<endl;
    if (Global->C2PA && !Global->C2PA->File_Name.empty())
        C2PA_Warning(Handler, Global, "C2PA signing, the external manifest "+Global->C2PA->File_Name.To_UTF8()+" does not match the file anymore, it is not used because there is now a manifest in the file");
    return true;
}

//---------------------------------------------------------------------------
//The file is only read, the manifest is written in another file
bool C2PA_Signing::Sign_Sidecar(Riff_Handler* Handler, Riff_Base::global* Global)
{
    C2PA_FileStreamContext Source;
    Source.F=C2PA_FileOpen(Global->File_Name, false);
    if (!Source.F)
    {
        C2PA_Error(Handler, Global, "C2PA signing, unable to open the file");
        return false;
    }

    const unsigned char* Manifest=NULL;
    int64_t Manifest_Size=-1;
    C2paStream* Stream=c2pa_create_stream(reinterpret_cast<StreamContext*>(&Source), C2PA_ReadCallback, C2PA_SeekCallback, NULL, NULL);
    if (Stream)
    {
        if (c2pa_builder_update_hash_from_stream(Builder, "audio/wav", Stream)==0)
            Manifest_Size=c2pa_builder_sign_embeddable(Builder, "application/c2pa", &Manifest);
        c2pa_release_stream(Stream);
    }
    fclose(Source.F);
    if (Manifest_Size<=0 || !Manifest)
    {
        C2PA_Error(Handler, Global, Failure_Get(IsModified, C2PA_LastError()));
        return false;
    }

    //Writing a temporary file, then replacing the previous external manifest if there is one
    Ztring RealName=File_RealName(File_C2PAName(Global->File_Name));
    Ztring TempFileName=RealName+__T(".tmp");
    FILE* F=C2PA_FileOpen(TempFileName, true);
    bool IsOk=F && fwrite(Manifest, 1, (size_t)Manifest_Size, F)==(size_t)Manifest_Size;
    if (F && fclose(F))
        IsOk=false;
    c2pa_free(Manifest);
    string Issue;
    if (IsOk)
    {
        bool Exists=File::Exists(RealName);
        File_CopyAttributes(Exists?RealName:Global->File_Name, TempFileName, !Exists); //The file itself may be read only
        Issue=C2PA_FileReplace(TempFileName, RealName);
    }
    else
    {
        if (F)
            File::Delete(TempFileName);
        Issue="unable to write the external manifest "+RealName.To_UTF8();
    }
    if (!Issue.empty())
    {
        C2PA_Error(Handler, Global, "C2PA signing, "+Issue);
        return false;
    }

    Handler->Information<<Global->File_Name.To_UTF8()<<": C2PA, signed, external manifest "<<RealName.To_UTF8()<<endl;
    Handler->PerFile_Information<<"C2PA, signed, external manifest "<<RealName.To_UTF8()<<endl;
    return true;
}

//---------------------------------------------------------------------------
void C2PA_SignedWarnings(Riff_Handler* Handler, Riff_Base::global* Global)
{
    if (Handler->C2PA_SignTA_URL.empty())
        C2PA_Warning(Handler, Global, "C2PA, there is no timestamp in the signature, it will not be valid after the end of the certificate");

    vector<vector<string> > History=C2PA_History(Global->C2PA->manifest, string());
    for (size_t Pos=0; Pos<History.size(); Pos++)
        if (!History[Pos][History_Status].compare(0, 7, "Invalid") && (!Pos || History[Pos][History_Manifest]!=History[Pos-1][History_Manifest]))
            C2PA_Warning(Handler, Global, "C2PA, manifest "+History[Pos][History_Manifest]+" of the history: "+History[Pos][History_Status]);
}
