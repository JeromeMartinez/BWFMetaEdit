// BWF MetaEdit CLI - A Command Line Interface for BWF MetaEdit
//
// This code was created in 2010 for the Library of Congress and the
// other federal government agencies participating in the Federal Agencies
// Digital Guidelines Initiative and it is in the public domain.
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#include "CLI/CLI_Split.h"
#include "ZenLib/File.h"
#include "ZenLib/Ztring.h"
#include "ZenLib/Utils.h"
#include <algorithm>
#include <iostream>
#include <map>
#include <set>
#include <vector>
using namespace std;
using namespace ZenLib;
//---------------------------------------------------------------------------

//***************************************************************************
// Helpers
//***************************************************************************

namespace
{

//---------------------------------------------------------------------------
const int64u Metadata_Size_Max=0x10000000; //Chunks other than data are loaded in memory

//---------------------------------------------------------------------------
struct split_exception
{
    string Message;
    split_exception(const string &Message_) : Message(Message_) {}
};

//---------------------------------------------------------------------------
struct chunk
{
    string  Name;
    string  Content; //Not filled if data
    int64u  Offset; //Position of the content in the file
    int64u  Size;
};

//---------------------------------------------------------------------------
struct section
{
    string  Fmt;
    int64u  Data_Offset; //Position of the audio data in the file
    int64u  Data_Size;
    int64u  Start; //In samples, from the beginning of the file, for the update of TimeReference
    string  Label;
};

//---------------------------------------------------------------------------
int16u L2(const string &Content, size_t Pos) {return LittleEndian2int16u(Content.c_str()+Pos);}
int32u L4(const string &Content, size_t Pos) {return LittleEndian2int32u(Content.c_str()+Pos);}
int64u L8(const string &Content, size_t Pos) {return LittleEndian2int64u(Content.c_str()+Pos);}

//---------------------------------------------------------------------------
string Read(File &F, int64u Size)
{
    string Content((size_t)Size, '\0');
    size_t Offset=0;
    while (Offset<Content.size())
    {
        size_t BytesRead=F.Read((int8u*)&Content[Offset], Content.size()-Offset);
        if (!BytesRead)
            throw split_exception("error while reading the file");
        Offset+=BytesRead;
    }
    return Content;
}

//---------------------------------------------------------------------------
void Write(File &F, const string &Content)
{
    if (F.Write((const int8u*)Content.c_str(), Content.size())!=Content.size())
        throw split_exception("error while writing the file");
}

//---------------------------------------------------------------------------
string Header(const char* Name, int64u Size)
{
    int8u Buffer[4];
    int32u2LittleEndian(Buffer, (int32u)Size);
    return string(Name, 4)+string((const char*)Buffer, 4);
}

//---------------------------------------------------------------------------
vector<chunk> Parse(File &F)
{
    vector<chunk> Chunks;

    int64u File_Size=F.Size_Get();
    if (File_Size<12)
        throw split_exception("not a WAVE file");
    string Riff=Read(F, 12);
    bool Is64=Riff.compare(0, 4, "RF64")==0 || Riff.compare(0, 4, "BW64")==0;
    if ((!Is64 && Riff.compare(0, 4, "RIFF")) || Riff.compare(8, 4, "WAVE"))
        throw split_exception("not a WAVE file");

    int64u Data_Size=(int64u)-1;
    int64u Pos=12;
    while (Pos+8<=File_Size)
    {
        F.GoTo(Pos);
        string Temp=Read(F, 8);
        chunk Chunk;
        Chunk.Name=Temp.substr(0, 4);
        Chunk.Offset=Pos+8;
        Chunk.Size=L4(Temp, 4);
        if (Chunk.Name=="RIFF" && Pos+12<=File_Size && !Read(F, 4).compare("WAVE"))
        {
            //Another WAVE file after the first one, its chunks are handled as if they were in the first one
            Pos+=12;
            continue;
        }
        if (Chunk.Name=="data" && Is64 && Chunk.Size==0xFFFFFFFF)
            Chunk.Size=Data_Size;
        if (Chunk.Size>File_Size-Chunk.Offset)
            throw split_exception("file is truncated or malformed");
        if (Chunk.Name!="data")
        {
            if (Chunk.Size>Metadata_Size_Max)
                throw split_exception("a metadata chunk is too big");
            Chunk.Content=Read(F, Chunk.Size);
        }
        if (Chunk.Name=="ds64" && Chunk.Size>=16)
            Data_Size=L8(Chunk.Content, 8);
        Chunks.push_back(Chunk);
        Pos=Chunk.Offset+Chunk.Size;
        if (Chunk.Size%2)
            Pos++; //Padding
    }

    return Chunks;
}

//---------------------------------------------------------------------------
// Chunks which are specific to a file or having positions/values related to the whole audio
bool IsCopied(const chunk &Chunk)
{
    static const char* Names[]={"fmt ", "data", "ds64", "fact", "cue ", "plst", "smpl", "levl", "PEAK", "MD5 ", "C2PA", "JUNK", "junk", "JUNQ", "junq", "FLLR", "fllr", "FILR", "filr", "PAD ", "pad "};
    for (size_t Pos=0; Pos<sizeof(Names)/sizeof(Names[0]); Pos++)
        if (Chunk.Name==Names[Pos])
            return false;
    return Chunk.Name!="LIST" || Chunk.Content.compare(0, 4, "adtl");
}

//---------------------------------------------------------------------------
string Bext_Update(string Content, int64u Start, int32u SamplingRate_First, int32u SamplingRate)
{
    if (Content.size()<348)
        return Content;

    //TimeReference
    int64u TimeReference=L8(Content, 338);
    if (SamplingRate_First!=SamplingRate && SamplingRate_First)
        TimeReference=(int64u)(((double)TimeReference)*SamplingRate/SamplingRate_First+0.5);
    int64u2LittleEndian((int8u*)&Content[338], TimeReference+Start);

    //Loudness, values are about the whole audio so they are set to the "not used" value
    if (L2(Content, 346)>=2 && Content.size()>=422)
        for (size_t Pos=412; Pos<422; Pos+=2)
            int16u2LittleEndian((int8u*)&Content[Pos], 0x7FFF);

    return Content;
}

//---------------------------------------------------------------------------
void Write_Sections(File &F, const string &FileName, const vector<chunk> &Chunks, const vector<section> &Sections)
{
    //Names
    size_t Dot=FileName.rfind('.');
    size_t Separator=FileName.find_last_of("/\\");
    if (Dot==string::npos || (Separator!=string::npos && Dot<Separator))
        Dot=FileName.size();
    vector<string> Names;
    for (size_t Pos=0; Pos<Sections.size(); Pos++)
    {
        string Number=Ztring::ToZtring((int64u)Pos+1).To_UTF8();
        if (Number.size()<3)
            Number.insert(0, 3-Number.size(), '0');
        Names.push_back(FileName.substr(0, Dot)+"."+Number+FileName.substr(Dot));
        if (File::Exists(Ztring().From_UTF8(Names.back())))
            throw split_exception(Names.back()+" already exists");
    }

    for (size_t Pos=0; Pos<Sections.size(); Pos++)
    {
        const section &Section=Sections[Pos];

        //Chunks before and after the audio
        string Before=Header("fmt ", Section.Fmt.size())+Section.Fmt;
        if (Section.Fmt.size()%2)
            Before+='\0';
        string After;
        bool IsAfter=false;
        set<string> Copied; //A chunk must be unique in a file
        for (size_t Chunk_Pos=0; Chunk_Pos<Chunks.size(); Chunk_Pos++)
        {
            const chunk &Chunk=Chunks[Chunk_Pos];
            if (Chunk.Name=="data")
                IsAfter=true;
            if (!IsCopied(Chunk) || !Copied.insert(Chunk.Name+(Chunk.Name=="LIST"?Chunk.Content.substr(0, 4):string())).second)
                continue;
            string &Destination=IsAfter?After:Before;
            Destination+=Header(Chunk.Name.c_str(), Chunk.Size);
            Destination+=Chunk.Name=="bext"?Bext_Update(Chunk.Content, Section.Start, L4(Sections[0].Fmt, 4), L4(Section.Fmt, 4)):Chunk.Content;
            if (Chunk.Size%2)
                Destination+='\0';
        }

        //Audio
        int64u Riff_Size=4+Before.size()+8+Section.Data_Size+Section.Data_Size%2+After.size();
        if (Riff_Size>=0xFFFFFFFF)
            throw split_exception("a section is too big (4 GiB or more)");
        File Out;
        if (!Out.Create(Ztring().From_UTF8(Names[Pos]), false))
            throw split_exception("can not create "+Names[Pos]);
        Write(Out, Header("RIFF", Riff_Size)+"WAVE"+Before+Header("data", Section.Data_Size));
        F.GoTo(Section.Data_Offset);
        for (int64u Remain=Section.Data_Size; Remain;)
        {
            int64u ToCopy=Remain<0x100000?Remain:0x100000;
            Write(Out, Read(F, ToCopy));
            Remain-=ToCopy;
        }
        if (Section.Data_Size%2)
            Write(Out, string(1, '\0'));
        Write(Out, After);

        cout<<Names[Pos]<<": from sample "<<Section.Start;
        if (!Section.Label.empty())
            cout<<", "<<Section.Label;
        cout<<endl;
    }
}

//---------------------------------------------------------------------------
vector<section> Sections_ByCue(const vector<chunk> &Chunks)
{
    //Content
    const chunk* Fmt=NULL;
    const chunk* Data=NULL;
    map<int64u, string> Positions; //Position in samples, label
    map<int32u, string> Labels;
    for (size_t Pos=0; Pos<Chunks.size(); Pos++)
    {
        const chunk &Chunk=Chunks[Pos];
        if ((Chunk.Name=="fmt " && Fmt) || (Chunk.Name=="data" && Data))
            throw split_exception("several "+Chunk.Name+" chunks");
        if (Chunk.Name=="fmt ")
            Fmt=&Chunk;
        if (Chunk.Name=="data")
            Data=&Chunk;
        if (Chunk.Name=="LIST" && !Chunk.Content.compare(0, 4, "adtl"))
            for (size_t Offset=4; Offset+12<=Chunk.Content.size();)
            {
                int64u Size=L4(Chunk.Content, Offset+4);
                if (Size>Chunk.Content.size()-Offset-8)
                    break; //Malformed
                if (Size>4 && !Chunk.Content.compare(Offset, 4, "labl"))
                    Labels[L4(Chunk.Content, Offset+8)]=string(Chunk.Content.substr(Offset+12, (size_t)Size-4).c_str()); //Up to the null character
                Offset+=8+(size_t)Size+Size%2;
            }
    }
    if (!Fmt || Fmt->Size<16 || !Data)
        throw split_exception("fmt or data chunk is missing");

    //Position of the samples is known only if there is no compression
    int16u Format=L2(Fmt->Content, 0);
    if (Format==0xFFFE && Fmt->Size>=26)
        Format=L2(Fmt->Content, 24);
    int64u Block=L2(Fmt->Content, 12);
    if ((Format!=1 && Format!=3) || !Block)
        throw split_exception("only PCM is supported");
    int64u Samples=Data->Size/Block;

    for (size_t Pos=0; Pos<Chunks.size(); Pos++)
        if (Chunks[Pos].Name=="cue " && Chunks[Pos].Size>=4)
        {
            const string &Content=Chunks[Pos].Content;
            int64u Count=L4(Content, 0);
            for (int64u Point=0; Point<Count && 4+(Point+1)*24<=Content.size(); Point++)
            {
                size_t Offset=(size_t)(4+Point*24);
                int64u Position=L4(Content, Offset+20);
                if (Position<Samples && (Positions.find(Position)==Positions.end() || Positions[Position].empty()))
                    Positions[Position]=Labels[L4(Content, Offset)];
            }
        }
    if (Positions.empty())
        throw split_exception("no cue point");
    Positions.insert(make_pair((int64u)0, string())); //Audio before the first cue point is kept

    vector<section> Sections;
    for (map<int64u, string>::iterator It=Positions.begin(); It!=Positions.end();)
    {
        section Section;
        Section.Fmt=Fmt->Content;
        Section.Start=It->first;
        Section.Label=It->second;
        Section.Data_Offset=Data->Offset+It->first*Block;
        ++It;
        Section.Data_Size=(It==Positions.end()?Data->Size:(It->first*Block))-Section.Start*Block;
        Sections.push_back(Section);
    }
    if (Sections.size()<2)
        throw split_exception("the only cue point is at the beginning of the file, nothing to split");

    return Sections;
}

//---------------------------------------------------------------------------
vector<section> Sections_ByFmt(const vector<chunk> &Chunks)
{
    vector<section> Sections;
    const chunk* Fmt=NULL;
    double Start=0; //In seconds, sampling rate may be different
    for (size_t Pos=0; Pos<Chunks.size(); Pos++)
    {
        const chunk &Chunk=Chunks[Pos];
        if (Chunk.Name=="fmt ")
        {
            if (Chunk.Size<16)
                throw split_exception("fmt chunk is too small");
            Fmt=&Chunk;
        }
        if (Chunk.Name=="data")
        {
            if (!Fmt)
                throw split_exception("data chunk without fmt chunk");
            int32u SamplingRate=L4(Fmt->Content, 4);
            int32u ByteRate=L4(Fmt->Content, 8);
            section Section;
            Section.Fmt=Fmt->Content;
            Section.Start=(int64u)(Start*SamplingRate+0.5);
            Section.Label=Ztring::ToZtring(SamplingRate).To_UTF8()+" Hz, "+Ztring::ToZtring(L2(Fmt->Content, 2)).To_UTF8()+" channel(s), "+Ztring::ToZtring(L2(Fmt->Content, 14)).To_UTF8()+" bits";
            Section.Data_Offset=Chunk.Offset;
            Section.Data_Size=Chunk.Size;
            Sections.push_back(Section);
            if (ByteRate)
                Start+=((double)Chunk.Size)/ByteRate;
        }
    }
    if (Sections.size()<2)
        throw split_exception("there is only one data chunk, nothing to split");

    return Sections;
}

//---------------------------------------------------------------------------
bool Split(const string &FileName, vector<section> (*Sections_Get)(const vector<chunk> &Chunks))
{
    try
    {
        File F;
        if (!F.Open(Ztring().From_UTF8(FileName)))
            throw split_exception("can not open the file");
        vector<chunk> Chunks=Parse(F);
        Write_Sections(F, FileName, Chunks, Sections_Get(Chunks));
    }
    catch (const split_exception &Exception)
    {
        cerr<<FileName<<": split error, "<<Exception.Message<<endl;
        return false;
    }

    return true;
}

} //namespace

//***************************************************************************
// Split
//***************************************************************************

//---------------------------------------------------------------------------
bool Split_ByCue (const string &FileName)
{
    return Split(FileName, Sections_ByCue);
}

//---------------------------------------------------------------------------
bool Split_ByFmt (const string &FileName)
{
    return Split(FileName, Sections_ByFmt);
}
