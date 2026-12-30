" Copyright 2026 The ICL Toolsets Authors. SPDX-License-Identifier: MIT
" IEEE 1687-2014 clause 6: ICL is a separate language from PDL/Tcl.
if exists('b:current_syntax')
  finish
endif
let s:save_cpo = &cpo
set cpo&vim
syntax case match
syntax iskeyword @,48-57,_,192-255

" Keep the expected name across intervening comments, including keyword names.
" Use the NFA engine for repeated comment and whitespace alternatives so
" long gaps do not exhaust the backtracking engine's 'maxmempattern'.
let s:block = '/\*\%(\_[^*]\|\*\+\_[^*/]\)*\*\+/'
" IEEE 6.3.6 includes CR. In mixed files Vim leaves it before some newlines,
" and neither skipwhite nor skipnl consumes it.
let s:gap = '\%(\_[ \t\r]\|//.*\n\|' . s:block . '\)*'
for s:target in ['iclName', 'iclValueName', 'iclAssignment', 'iclTypeName', 'iclLinkName', 'iclLinkOf', 'iclProtocol',
      \ 'iclInstanceName', 'iclTypeReference', 'iclScope', 'iclEnumName',
      \ 'iclLogicName', 'iclValues', 'iclCallback', 'iclCallbackScope', 'iclInterface',
      \ 'iclGenericBody', 'iclEntity', 'iclEntityEnd', 'iclInstruction',
      \ 'iclLegacyBody', 'iclMuxName', 'iclMuxSelector', 'iclString']
  execute 'syntax cluster ' . s:target . ' contains=' . s:target . ',' . s:target . 'Comment'
  execute 'syntax match ' . s:target . 'Comment contained transparent !\%#=2\r\+\|//.*\|' . s:block
        \ . '! contains=iclLineComment,iclBlockComment nextgroup=@' . s:target . ' skipwhite skipnl skipempty'
endfor
unlet s:target

syntax keyword iclTypeKeyword Module nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax keyword iclTypeKeyword Enum nextgroup=@iclEnumName skipwhite skipnl skipempty
syntax keyword iclDeclaration LogicSignal PortGroup nextgroup=@iclLogicName skipwhite skipnl skipempty
" Enum members and logic operands can use any keyword as a name.
syntax match iclEnumName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclTypeName nextgroup=@iclValues skipwhite skipnl skipempty
syntax match iclLogicName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclValues skipwhite skipnl skipempty
syntax cluster iclExpression contains=iclName,iclParameter,iclNumber,iclOperator,iclConditional,iclBlockComment,iclLineComment
" LogicSignal can carry an index or range before its expression.
syntax region iclValues contained transparent start=/\[/ end=/\]/ end=/\ze[;{}]/
      \ contains=@iclExpression nextgroup=@iclValues skipwhite skipnl skipempty
" Lists in an AccessLink may include quoted braces or further nested lists.
syntax region iclValues contained transparent start=/{/ end=/}/ contains=@iclExpression,iclString,iclValues
syntax keyword iclTypeReference Of RefEnum nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax match iclTypeName contained /\<[A-Za-z][A-Za-z0-9_]*\>/ nextgroup=@iclScope skipwhite skipnl skipempty
syntax match iclTypeName contained /::/ nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax match iclScope contained transparent /::/ contains=iclTypeName nextgroup=@iclTypeName skipwhite skipnl skipempty
" AccessLink selects a protocol, while Instance can name a module called Generic.
syntax keyword iclDeclaration AccessLink nextgroup=@iclLinkName skipwhite skipnl skipempty
syntax match iclLinkName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclLinkOf skipwhite skipnl skipempty
if get(g:, 'icl_pdl_modern_syntax_groups', 0)
  syntax keyword iclLinkOf contained Of nextgroup=@iclProtocol skipwhite skipnl skipempty
else
  " Keep the original synID() name while selecting the AccessLink protocol.
  syntax match iclLinkOf contained transparent /\<Of\>/ contains=iclTypeReference
        \ nextgroup=@iclProtocol skipwhite skipnl skipempty
endif
" IEEE 6.4.17. Only the two 1149.1 protocols have a structured body.
syntax match iclProtocol contained transparent /[A-Za-z][A-Za-z0-9_]*/
      \ contains=iclTypeName nextgroup=@iclGenericBody skipwhite skipnl skipempty
syntax match iclProtocol contained transparent /Generic\>/
      \ contains=iclConstant nextgroup=@iclGenericBody skipwhite skipnl skipempty
syntax match iclProtocol contained transparent /STD_1149_1_20\%(01\|13\)\>/ contains=iclConstant
" LiU and ScanWorks use an undated protocol and a distinct entity header.
" Require both so other generic bodies remain free text.
syntax keyword iclConstant contained STD_1149_1
syntax keyword iclProperty contained BSDL_Entity
execute 'syntax match iclProtocol contained transparent !\%#=2\<STD_1149_1\>' . s:gap . '{' . s:gap
      \ . 'BSDL_Entity\>\ze' . s:gap . '[A-Za-z][A-Za-z0-9_]*' . s:gap . ';!'
      \ . ' contains=iclConstant,iclProperty,iclLineComment,iclBlockComment nextgroup=@iclLegacyBody skipwhite skipnl skipempty'
syntax region iclLegacyBody contained transparent start=/[A-Za-z][A-Za-z0-9_]*/ end=/}/
      \ contains=iclName,iclLegacyInstruction,iclString,iclLineComment,iclBlockComment
" Start nested generic text after the instruction's own opening brace.
syntax region iclLegacyInstruction contained transparent matchgroup=iclLegacyBrace start=/{/ end=/}/
      \ contains=iclDeclaration,iclProperty,iclGenericBody,iclString,iclLineComment,iclBlockComment
syntax keyword iclDeclaration contained ScanPath nextgroup=@iclValues skipwhite skipnl skipempty
" In generic AccessLink text only double quotes can protect a brace.
syntax match iclGenericQuote contained transparent /"/ contains=iclString
syntax region iclGenericBody contained transparent start=/{/ end=/}/
      \ contains=iclGenericBody,iclGenericQuote,iclLineComment,iclBlockComment
" An entity introduces a sequence of named instruction blocks.
" ScanInterface and ActiveSignals consume their own nested list braces.
syntax keyword iclProperty BSDLEntity nextgroup=@iclEntity skipwhite skipnl skipempty
syntax match iclEntity contained transparent /[A-Za-z][A-Za-z0-9_]*/
      \ contains=iclName nextgroup=@iclEntityEnd skipwhite skipnl skipempty
syntax match iclEntityEnd contained transparent /;/ nextgroup=@iclInstruction skipwhite skipnl skipempty
execute 'syntax region iclInstruction contained transparent matchgroup=iclName start=!\%#=2[A-Za-z][A-Za-z0-9_]*\ze'
      \ . s:gap . '{! matchgroup=NONE end=/}/ contains=TOP nextgroup=@iclInstruction skipwhite skipnl skipempty'
" Origen's lowercase of applies only after an instance name.
syntax keyword iclDeclaration Instance nextgroup=@iclInstanceName skipwhite skipnl skipempty
syntax match iclInstanceName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclTypeReference skipwhite skipnl skipempty
syntax keyword iclTypeReference contained of nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax keyword iclName of
" An AccessLink lists names in braces immediately after ScanInterface.
syntax cluster iclInterface add=iclName,iclValues
syntax keyword iclDeclaration ScanInterface nextgroup=@iclInterface skipwhite skipnl skipempty
syntax keyword iclProperty ActiveSignals nextgroup=@iclValues skipwhite skipnl skipempty
" LiU ScanMux can omit SelectedBy before a single selector.
syntax keyword iclDeclaration ScanMux nextgroup=@iclMuxName skipwhite skipnl skipempty
syntax match iclMuxName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclMuxSelector skipwhite skipnl skipempty
syntax region iclMuxSelector contained transparent start=/\[/ end=/\]/ end=/\ze[;{}]/
      \ contains=@iclExpression nextgroup=@iclMuxSelector skipwhite skipnl skipempty
execute 'syntax match iclMuxSelector contained transparent !\%#=2\<[A-Za-z][A-Za-z0-9_]*\>\ze'
      \ . s:gap . '{! contains=iclName'
syntax keyword iclDeclaration Parameter LocalParameter Attribute nextgroup=@iclValueName skipwhite skipnl skipempty
syntax match iclValueName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclAssignment skipwhite skipnl skipempty
syntax keyword iclDeclaration Alias
      \ ScanRegister DataRegister DataMux ClockMux
      \ OneHotScanGroup OneHotDataGroup
      \ NameSpace UseNameSpace nextgroup=@iclName skipwhite skipnl skipempty
syntax keyword iclPort ScanInPort ScanOutPort ShiftEnPort CaptureEnPort UpdateEnPort
      \ SelectPort ResetPort TCKPort ClockPort ToClockPort TMSPort TRSTPort
      \ ToTCKPort ToTMSPort ToTRSTPort ToShiftEnPort ToCaptureEnPort ToUpdateEnPort
      \ ToResetPort ToSelectPort ToIRSelectPort AddressPort WriteEnPort ReadEnPort
      \ DataInPort DataOutPort nextgroup=@iclName skipwhite skipnl skipempty
" Tessent Shell 2023.4 port functions.
syntax keyword iclPort DataInOutPort IRSelectPort nextgroup=@iclName skipwhite skipnl skipempty
syntax match iclName contained /\<[A-Za-z][A-Za-z0-9_]*\>/
syntax keyword iclProperty AccessTogether ActivePolarity AddressValue
      \ FreqDivider FreqMultiplier Period iApplyEndState LaunchEdge
syntax keyword iclProperty AllowBroadcastOnScanInterface Chain
      \ DefaultLoadValue DifferentialInvOf Enable InputPort Port ResetValue SelectedBy
      \ Source CaptureSource ScanInSource ReadDataSource
      \ WriteDataSource WriteEnSource nextgroup=@iclName skipwhite skipnl skipempty
" A callback has a qualified module name followed by a procedure name.
syntax keyword iclProperty ReadCallBack WriteCallBack nextgroup=@iclCallback skipwhite skipnl skipempty
syntax match iclCallback contained transparent /::/ contains=iclTypeName nextgroup=@iclCallback skipwhite skipnl skipempty
syntax match iclCallback contained transparent /\$\=[A-Za-z][A-Za-z0-9_]*/
      \ contains=iclParameter,iclTypeName nextgroup=@iclCallbackScope skipwhite skipnl skipempty
syntax cluster iclCallbackScope add=iclName,iclParameter
syntax match iclCallbackScope contained transparent /::/ contains=iclTypeName nextgroup=@iclCallback skipwhite skipnl skipempty
syntax keyword iclConstant STD_1149_1_2001 STD_1149_1_2013 Generic High Low Rising Falling
syntax match iclInclude /#include\>/ nextgroup=@iclString skipwhite skipnl skipempty
syntax match iclParameter /\$[A-Za-z][A-Za-z0-9_]*/
" Origen compatibility. A complete IEEE number wins at the same apostrophe.
syntax match iclString /\%#=2\w\@<!'\%(\_[^'\\]\|\\\_.\)*'\w\@!/
syntax match iclNumber /\<[0-9][0-9_]*\>/
" Mirror lexer NUMGAP; keep comments inside a literal in their comment groups.
execute 'syntax match iclNumber !\%#=2\<[0-9][0-9_]*' . s:gap . '[afpnum]\=s\>! contains=iclBlockComment,iclLineComment'
" Decimal widths already have the number color. Start at the apostrophe
" or a parameter so Vim can skip unrelated numbers and vector indices.
" Avoid taking a numeric prefix from an Origen label or path. A second
" quote can introduce another literal. Keep // and /* after a number.
" Use \ze instead of nested lookarounds on every digit of a long vector.
" Look past decimal callback arguments. A word in 'hA5 123 status // text'
" still belongs to the Origen label, so the slashes cannot start a comment.
let s:number_end = '\>\ze\%(\_[ \t\r]\+[0-9][0-9_]*\)*\_[ \t\r]*'
      \ . '\%(\%$\|[^ \t\rA-Za-z0-9_.#@\\''/-]\|''\w\|[/-]\%($\|\A\)\)'
for s:width in ['', '\$[A-Za-z][A-Za-z0-9_]*' . s:gap]
  execute 'syntax match iclNumber !\%#=2' . s:width . "'\\%("
        \ . '[bB]' . s:gap . '[01xX][01xX_]*'
        \ . '\|[hH]' . s:gap . '[0-9a-fA-FxX][0-9a-fA-FxX_]*'
        \ . '\|[dD]' . s:gap . '[0-9][0-9_]*'
        \ . '\)' . s:number_end . '! contains=iclBlockComment,iclLineComment'
endfor
" Only parameter and attribute values can concatenate Origen strings.
" A comma in a mux selector must leave the next number and colon alone.
execute 'syntax region iclAssignment contained transparent start=!\%#=2=\ze' . s:gap . '[''"$]!'
      \ . ' end=/\ze[;{}]/ contains=TOP'
" A word, path or escape after decimal fields identifies label text.
" Stop before a parameter, another radix or a comment. Consume an escape
" in full so its apostrophe cannot end the label.
let s:after_comma = ',\%(\_[0-9_,() \t\r+*%~-]\|/\_[0-9( \t\r]\)*'
      \ . '\%([a-zA-Z.:@#!?]\|/[a-zA-Z_.]\|\\\_.\)'
      \ . '\|,\_[ \t\r]*/[/*]\@!'
" With only numbers or arithmetic after a comma, require a closing quote
" before any statement end, double quote or comment. A quote inside a
" comment on an IEEE concatenation must not turn it into an Origen label.
" Pair a slash with the next character or escape to avoid testing for
" comments at every position. A final slash can precede the closing quote.
let s:quoted_list = ',\%(\_[^''";/\\]\|/\_[^''";*/\\]\|/\=\\\_.\)*/\='
" Keep the left boundary check outside the transparent match so a sized
" literal such as 8'hF cannot be hidden before iclString checks it.
execute 'syntax match iclLabel contained containedin=iclAssignment transparent ?\%#=2\w\@<!''[bBdDhH]\_[0-9a-fA-FxX_ \t\r]\+'
      \ . '\%(\%([^[:alnum:]_ \t\r''";{},/\\]\|/[/*]\@!\|' . s:after_comma . '\)'
      \ . '\%(\_[^''\\]\|\\\_.\)*\|' . s:quoted_list . '\)''\ze' . s:gap . '[,;]?'
      \ . ' contains=iclString'
unlet s:block s:gap s:width s:number_end s:after_comma s:quoted_list
" Integer expressions take numbers, parameters and parentheses (6.3.12).
" Looking for a bare name after each arithmetic operator rescans the line.
syntax match iclOperator /[~!&|^=+*%\/<>-]/ nextgroup=@iclName skipwhite skipnl skipempty
syntax match iclOperator /[+*%\/-]\ze[ \t]*[0-9$(]/
" Hierarchical paths, concatenations and mux branches. Scope uses iclScope above.
syntax match iclSeparator transparent /[.,:]/ nextgroup=@iclName skipwhite skipnl skipempty
" Group arithmetic runs so the assignment looks for its end only once
" per run. Leave comments and quoted values to the surrounding region.
syntax match iclArithmetic contained containedin=iclAssignment transparent
      \ /\%#=2\%([+*%\/-][ \t(]*\%([0-9][0-9_]*\|\$[A-Za-z][A-Za-z0-9_]*\)[) \t]*\)\+/
      \ contains=iclParameter,iclNumber,iclOperator
" Tessent LogicSignal expressions. Skip namespace and range colons.
syntax region iclConditional transparent matchgroup=iclOperator start=/?/
      \ skip=/::/ end=/:/ end=/\ze[;}]/ contains=@iclExpression
syntax region iclConditionalRange contained containedin=iclConditional transparent start=/\[/ end=/\]/ end=/\ze[;}]/ contains=@iclExpression
syntax match iclConstant /<[DR]>/
syntax region iclString start=/"/ skip=/\\\\\|\\"/ end=/"/
syntax keyword iclTodo TODO FIXME XXX NOTE contained
syntax region iclBlockComment start=/\/\*/ end=/\*\// contains=iclTodo,@Spell
syntax match iclLineComment /\/\/.*/ contains=iclTodo,@Spell
" A jump into a long enum or generic AccessLink needs its opening context.
syntax sync fromstart

highlight default link iclTypeKeyword Structure
highlight default link iclTypeReference Keyword
highlight default link iclTypeName Type
highlight default link iclDeclaration Keyword
highlight default link iclPort Type
highlight default link iclName Identifier
highlight default link iclLinkOf iclTypeReference
highlight default link iclProperty Keyword
highlight default link iclConstant Constant
highlight default link iclInclude Include
highlight default link iclParameter Identifier
highlight default link iclNumber Number
highlight default link iclOperator Operator
highlight default link iclString String
highlight default link iclTodo Todo
highlight default link iclBlockComment Comment
highlight default link iclLineComment Comment
let b:current_syntax = 'icl'
let &cpo = s:save_cpo
unlet s:save_cpo
