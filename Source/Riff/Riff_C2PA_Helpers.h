// BWF MetaEdit Riff - RIFF stuff for BWF MetaEdit
//
// This code was created in 2010 for the Library of Congress and the
// other federal government agencies participating in the Federal Agencies
// Digital Guidelines Initiative and it is in the public domain.
//
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
//+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++

//---------------------------------------------------------------------------
#ifndef Riff_C2PA_HelpersH
#define Riff_C2PA_HelpersH
#if defined(ENABLE_C2PA)
//---------------------------------------------------------------------------

//---------------------------------------------------------------------------
#include "Riff/Riff_Base.h"
#include "Riff/Riff_Handler.h"

//---------------------------------------------------------------------------
#include <utility>
#include <vector>
struct C2paBuilder;
struct C2paContext;
struct C2paSigner;

//---------------------------------------------------------------------------
bool C2PA_Load();
void C2PA_Unload();
bool C2PA_Available();
void C2PA_Validate(Riff_Handler* Handler, Riff_Base::global* Global);

//---------------------------------------------------------------------------
//Signing is in 2 steps:
//- Prepare(), before the file is modified: checks everything which can be checked, and reads the existing manifest
//  while it still matches the content of the file
//- Sign(), once the modified file is written
class C2PA_Signing
{
public:
    C2PA_Signing();
    ~C2PA_Signing();

    //Metadata: JSON-LD name (with prefix) and value, added to the signed manifest if not empty
    bool Prepare(Riff_Handler* Handler, Riff_Base::global* Global, bool IsModified, const std::vector<std::pair<std::string, std::string> >& Metadata);
    bool Sign(Riff_Handler* Handler, Riff_Base::global* Global);

private:
    C2PA_Signing(const C2PA_Signing&);
    C2PA_Signing& operator=(const C2PA_Signing&);

    C2paContext*    Context;
    C2paSigner*     Signer;
    C2paBuilder*    Builder;
};

//---------------------------------------------------------------------------
#endif // defined(ENABLE_C2PA)
#endif // Riff_C2PA_HelpersH