// BWF MetaEdit Riff - RIFF stuff for BWF MetaEdit
//
// This code was created in 2010 for the Library of Congress and the
// other federal government agencies participating in the Federal Agencies
// Digital Guidelines Initiative and it is in the public domain.
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#include "Riff/Riff_Chunks.h"
//---------------------------------------------------------------------------

//***************************************************************************
// WAVE dbmd (Dolby metadata), binary content stored as an hexadecimal string
//***************************************************************************

//---------------------------------------------------------------------------
void Riff_WAVE_dbmd::Read_Internal ()
{
    //Integrity
    if (Global->dbmd)
        throw exception_valid("2 dbmd chunks");

    //Reading
    Read_Internal_ReadAllInBuffer();

    //Content is not decoded, only export and import of the whole chunk are possible
    if (!Global->UnsupportedChunks.empty())
        Global->UnsupportedChunks+=" ";
    Global->UnsupportedChunks+="dbmd";

    //Filling
    Global->dbmd=new Riff_Base::global::chunk_strings;
    string Value;
    Value.reserve((size_t)Chunk.Content.Size*2);
    for (size_t Pos=0; Pos<Chunk.Content.Size; Pos++)
    {
        Value+="0123456789ABCDEF"[Chunk.Content.Buffer[Pos]>>4];
        Value+="0123456789ABCDEF"[Chunk.Content.Buffer[Pos]&0xF];
    }
    Global->dbmd->Strings["dbmd"]=Value;
}

//***************************************************************************
// Modify
//***************************************************************************

//---------------------------------------------------------------------------
void Riff_WAVE_dbmd::Modify_Internal ()
{
    if (Chunk.Content.IsRemovable)
        return;

    if (Global->dbmd==NULL
     || Global->dbmd->Strings["dbmd"].empty())
    {
        Chunk.Content.IsRemovable=true;
        return;
    }

    //Calculating size
    const string &Value=Global->dbmd->Strings["dbmd"];
    if (Value.size()/2>=0xFFFFFFFF)
        return; //TODO: error

    //Creating buffer
    Chunk.Content.Buffer_Offset=0;
    Chunk.Content.Size=Value.size()/2;
    delete[] Chunk.Content.Buffer; Chunk.Content.Buffer=new int8u[Value.size()/2];
    for (size_t Pos=0; Pos<Value.size()/2; Pos++)
    {
        int8u Byte=0;
        for (size_t Pos2=0; Pos2<2; Pos2++)
        {
            char Digit=Value[Pos*2+Pos2]; //Format is checked by IsValid()
            Byte=(int8u)((Byte<<4)|(Digit<='9'?(Digit-'0'):((Digit&~0x20)-'A'+10)));
        }
        Chunk.Content.Buffer[Pos]=Byte;
    }

    Chunk.Content.IsModified=true;
    Chunk.Content.Size_IsModified=true;
}

//***************************************************************************
// Write
//***************************************************************************

//---------------------------------------------------------------------------
void Riff_WAVE_dbmd::Write_Internal ()
{
    Riff_Base::Write_Internal(Chunk.Content.Buffer, (size_t)Chunk.Content.Size);
}

