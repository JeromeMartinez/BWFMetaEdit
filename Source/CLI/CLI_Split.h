// BWF MetaEdit CLI - A Command Line Interface for BWF MetaEdit
//
// This code was created in 2010 for the Library of Congress and the
// other federal government agencies participating in the Federal Agencies
// Digital Guidelines Initiative and it is in the public domain.
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#ifndef CLI_SplitH
#define CLI_SplitH
//---------------------------------------------------------------------------

#include <string>

//***************************************************************************
// Split
//***************************************************************************

//---------------------------------------------------------------------------
// Create one file per section (FileName.001.wav, FileName.002.wav...), input file is not modified
// Return false in case of error (message is sent to cerr)
bool Split_ByCue (const std::string &FileName);
bool Split_ByFmt (const std::string &FileName);

#endif
