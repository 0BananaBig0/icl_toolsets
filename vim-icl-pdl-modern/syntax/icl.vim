" Copyright 2026 The ICL Toolsets Authors. SPDX-License-Identifier: MIT
" IEEE 1687-2014 clause 6: ICL is a separate language from PDL/Tcl.
if exists('b:current_syntax')
  finish
endif
let s:save_cpo = &cpo
set cpo&vim
syntax case match

" Keep the expected name across comments and CR bytes missed by skipwhite.
let s:block = '/\*\%(\_[^*]\|\*\+\_[^*/]\)*\*\+/'
let s:gap = '\%(\_[ \t\r]\|//.*\n\|' . s:block . '\)*'
for s:target in ['iclName', 'iclTypeName', 'iclLinkName', 'iclLinkOf', 'iclProtocol', 'iclPayload',
      \ 'iclEntity', 'iclInstruction', 'iclInstructionBody',
      \ 'iclInstanceName', 'iclTypeReference', 'iclScope', 'iclEnumName',
      \ 'iclMuxName', 'iclMuxSelector', 'iclLogicName', 'iclValueBody', 'iclInterface', 'iclCallbackType', 'iclCallbackTail']
  execute 'syntax cluster ' . s:target . ' contains=' . s:target . ',' . s:target . 'Comment'
  execute 'syntax match ' . s:target . 'Comment contained transparent #\r\+\|//.*\|' . s:block
        \ . '# contains=iclLineComment,iclBlockComment nextgroup=@' . s:target . ' skipwhite skipnl skipempty'
endfor
unlet s:target

" In enum, logic and AccessLink selection bodies, words are operands.
syntax keyword iclTypeKeyword Enum nextgroup=@iclEnumName skipwhite skipnl skipempty
syntax match iclEnumName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclTypeName nextgroup=@iclValueBody skipwhite skipnl skipempty
syntax keyword iclDeclaration LogicSignal PortGroup nextgroup=@iclLogicName skipwhite skipnl skipempty
syntax match iclLogicName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclValueBody skipwhite skipnl skipempty
syntax cluster iclValues contains=iclName,iclOperator,iclNumber,iclParameter,iclBlockComment,iclLineComment,iclConditional
syntax cluster iclValueBody add=iclLogicIndex
syntax region iclLogicIndex contained transparent start=/\[/ end=/\]/ end=/\ze[;{}]/
      \ contains=iclNumber,iclParameter,iclOperator,iclLineComment,iclBlockComment
      \ nextgroup=@iclValueBody skipwhite skipnl skipempty
" PortGroup permits adjacent names. Look for declaration punctuation
" outside comments, including a module brace on the next line.
execute 'syntax region iclValueBody contained transparent start=/{/ end=/}/'
      \ . ' end=#^\s*\ze[A-Za-z]\w*\s\+[A-Za-z]\%([^/{};=]*\)\@>' . s:gap . '[;{=]# contains=@iclValues'
syntax keyword iclTypeKeyword Module nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax keyword iclTypeReference Of RefEnum nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax match iclTypeName contained /\<[A-Za-z][A-Za-z0-9_]*\>/ nextgroup=@iclScope skipwhite skipnl skipempty
syntax match iclTypeName contained /::/ nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax match iclScope contained transparent /::/ contains=iclTypeName nextgroup=@iclTypeName skipwhite skipnl skipempty
" AccessLink selects a protocol, while Instance can name a module called Generic.
syntax keyword iclDeclaration AccessLink nextgroup=@iclLinkName skipwhite skipnl skipempty
syntax match iclLinkName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclLinkOf skipwhite skipnl skipempty
syntax keyword iclLinkOf contained Of nextgroup=@iclProtocol skipwhite skipnl skipempty
" IEEE 6.4.17: only a standard TAP has an ICL instruction list. A custom
" controller owns its payload, with balanced braces outside strings/comments.
syntax match iclProtocol contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclTypeName nextgroup=@iclPayload skipwhite skipnl skipempty
syntax match iclProtocol contained transparent /\<Generic\>/
      \ contains=iclConstant nextgroup=@iclPayload skipwhite skipnl skipempty
syntax match iclProtocol contained transparent /\<STD_1149_1_\%(2001\|2013\)\>/ contains=iclConstant
" Recover after an unfinished link only when a simple final module consumes
" all remaining braces. A bare Module line can itself be valid payload text.
syntax region iclPayload contained transparent start=/{/ end=/}/
      \ end=#^\zeModule\s\+[A-Za-z]\w*\_s*{\%(\_[^{}"/]\|{\_[^{}"/]*}\)*}\_s*\%$#
      \ contains=iclPayload,iclPayloadString,iclLineComment,iclBlockComment
" Only double quotes protect braces in IEEE controller text. Let the
" normal string region extend this opener without enabling Origen quotes.
syntax match iclPayloadString contained transparent /"/ contains=iclString
" Origen's lowercase of applies only after an instance name.
syntax keyword iclDeclaration Instance nextgroup=@iclInstanceName skipwhite skipnl skipempty
syntax match iclInstanceName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclTypeReference skipwhite skipnl skipempty
syntax keyword iclTypeReference contained of nextgroup=@iclTypeName skipwhite skipnl skipempty
syntax keyword iclName of
" LiU listings 3 and 8 omit SelectedBy. Keep the IEEE property in charge
" whenever it is present, including after an optional range or comment.
syntax keyword iclDeclaration ScanMux nextgroup=@iclMuxName skipwhite skipnl skipempty
syntax match iclMuxName contained transparent /\<[A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclMuxSelector skipwhite skipnl skipempty
syntax region iclMuxSelector contained transparent start=/\[/ end=/\]/ end=/\ze[;{}]/
      \ contains=iclNumber,iclParameter,iclOperator,iclLineComment,iclBlockComment
      \ nextgroup=@iclMuxSelector skipwhite skipnl skipempty
execute 'syntax match iclMuxSelector contained transparent #\<\%(SelectedBy\>\)\@![A-Za-z][A-Za-z0-9_]*\ze'
      \ . s:gap . '{# contains=iclName'
syntax keyword iclDeclaration Parameter LocalParameter Attribute Alias
      \ ScanRegister DataRegister DataMux ClockMux
      \ OneHotScanGroup OneHotDataGroup
      \ NameSpace UseNameSpace nextgroup=@iclName skipwhite skipnl skipempty
syntax keyword iclPort ScanInPort ScanOutPort ShiftEnPort CaptureEnPort UpdateEnPort
      \ SelectPort ResetPort TCKPort ClockPort ToClockPort TMSPort TRSTPort
      \ ToTCKPort ToTMSPort ToTRSTPort ToShiftEnPort ToCaptureEnPort ToUpdateEnPort
      \ ToResetPort ToSelectPort ToIRSelectPort AddressPort WriteEnPort ReadEnPort
      \ DataInPort DataOutPort nextgroup=@iclName skipwhite skipnl skipempty
syntax match iclName contained /\<[A-Za-z][A-Za-z0-9_]*\>/
syntax cluster iclInterface add=iclName,iclValueBody
syntax keyword iclDeclaration ScanInterface nextgroup=@iclInterface skipwhite skipnl skipempty
syntax keyword iclProperty ActiveSignals nextgroup=@iclValueBody skipwhite skipnl skipempty
syntax keyword iclProperty AccessTogether ActivePolarity AddressValue
      \ FreqDivider FreqMultiplier Period iApplyEndState LaunchEdge
syntax keyword iclProperty Source CaptureSource ScanInSource ReadDataSource
      \ WriteDataSource WriteEnSource AllowBroadcastOnScanInterface Chain
      \ DifferentialInvOf Enable InputPort Port SelectedBy DefaultLoadValue ResetValue
      \ nextgroup=@iclName skipwhite skipnl skipempty

" In an IEEE AccessLink, the instruction name may itself be ScanInterface.
syntax keyword iclProperty BSDLEntity nextgroup=@iclEntity skipwhite skipnl skipempty
syntax region iclEntity contained transparent start=/\<[A-Za-z]/ end=/;/ end=/\ze[{}]/
      \ contains=iclName,iclBlockComment,iclLineComment nextgroup=@iclInstruction skipwhite skipnl skipempty
syntax match iclInstruction contained transparent /\<\%(Module\s\+[A-Za-z]\)\@![A-Za-z][A-Za-z0-9_]*\>/
      \ contains=iclName nextgroup=@iclInstructionBody skipwhite skipnl skipempty
" Module { ... } is an instruction, but Module name starts a new definition.
syntax region iclInstructionBody contained transparent start=/{/ end=/}/ end=/^\s*\zeModule\s\+[A-Za-z]/
      \ contains=iclDeclaration,iclProperty,iclBlockComment,iclLineComment
      \ nextgroup=@iclInstruction skipwhite skipnl skipempty

" Callback module and optional namespaces precede a procedure name or parameter.
syntax keyword iclProperty ReadCallBack WriteCallBack nextgroup=@iclCallbackType skipwhite skipnl skipempty
syntax match iclCallbackType contained transparent /::/ contains=iclTypeName nextgroup=@iclCallbackType skipwhite skipnl skipempty
syntax match iclCallbackType contained transparent /\$\=[A-Za-z][A-Za-z0-9_]*/
      \ contains=iclTypeName,iclParameter nextgroup=@iclCallbackTail skipwhite skipnl skipempty
syntax match iclCallbackTail contained transparent /::/ contains=iclTypeName nextgroup=@iclCallbackType skipwhite skipnl skipempty
syntax match iclCallbackTail contained transparent /\$\=[A-Za-z][A-Za-z0-9_]*/ contains=iclName,iclParameter
syntax keyword iclConstant STD_1149_1_2001 STD_1149_1_2013 Generic High Low Rising Falling
syntax match iclInclude /#include\>/
syntax match iclParameter /\$[A-Za-z][A-Za-z0-9_]*/
" Origen compatibility. Later IEEE number matches win at the same apostrophe.
syntax match iclString /\w\@<!'\%([^'\\]\|\\.\)*'\w\@!/
syntax match iclNumber /\<[0-9][0-9_]*\>/
" Mirror lexer NUMGAP; keep comments inside a literal in their comment groups.
execute 'syntax match iclNumber #\<[0-9][0-9_]*' . s:gap . '[afpnum]\=s\># contains=iclBlockComment,iclLineComment'
let s:based = '\%(\%(\<[0-9][0-9_]*\|\$[A-Za-z][A-Za-z0-9_]*\)' . s:gap . '\)\='
" Match the optional width and interleaved comments once for all three bases.
let s:digits = '[bB]' . s:gap . '[01xX][01xX_]*'
      \ . '\|[hH]' . s:gap . '[0-9a-fA-FxX][0-9a-fA-FxX_]*'
      \ . '\|[dD]' . s:gap . '[0-9][0-9_]*'
execute "syntax match iclNumber #" . s:based . "'\\%(" . s:digits . '\)\># contains=iclBlockComment,iclLineComment'
" After a jump deep into an enum, the previous terminator and the next
" assignment identify a member even when the opening brace is out of range.
execute 'syntax match iclEnumSep transparent #;\ze' . s:gap . '[A-Za-z][A-Za-z0-9_]*'
      \ . s:gap . '=# nextgroup=@iclName skipwhite skipnl skipempty'
unlet s:block s:gap s:based s:digits
syntax match iclOperator /[+*%\/<>-]/
syntax match iclOperator /[~!&|^=]/ nextgroup=@iclName skipwhite skipnl skipempty
" A path component, concatenation term or mux arm may reuse any keyword.
syntax match iclSeparator transparent /[.,:]/ nextgroup=@iclName skipwhite skipnl skipempty
" Tessent LogicSignal expressions. Skip namespace and range colons.
syntax region iclConditional transparent matchgroup=iclOperator start=/?/
      \ skip=/::/ end=/:/ end=/\ze[;}]/ contains=@iclValues nextgroup=@iclName skipwhite skipnl skipempty
syntax region iclConditionalRange contained containedin=iclConditional transparent start=/\[/ end=/\]/ end=/\ze[;}]/ contains=TOP
syntax match iclConstant /<[DR]>/
syntax region iclString start=/"/ skip=/\\\\\|\\"/ end=/"/
syntax keyword iclTodo TODO FIXME XXX NOTE contained
syntax region iclBlockComment start=/\/\*/ end=/\*\// contains=iclTodo,@Spell
syntax match iclLineComment /\/\/.*/ contains=iclTodo,@Spell
" Reconstruct multiline names and enum bodies on jumps without rescanning the file.
syntax sync ccomment iclBlockComment minlines=100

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
