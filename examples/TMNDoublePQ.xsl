<!--=======================================================================-->
<!--  TMNDoublePQ.xsl                                                      -->
<!--  The interpreter of the Turing machine                                -->
<!--=======================================================================-->
<!-- Example of the program for the Turing machine.                        -->
<!-- The program replaces an array of the characters P with another array, -->
<!-- where each of the Ps was changed with two Qs (one per cell).          -->
<!-- If, for instance, in the beginning of the TM's job there are exactly  -->
<!-- ten of the characters P on the tape (followed one by another) and     -->
<!-- the pointer indicates to the first of them, then, when the machine    -->
<!-- will stop, the tape will contain twenty Qs followed one by another.   -->
<!-- The tape's borders are being worked on: the empty cells are added     -->
<!-- on the left hand and the right hand of the tape, if that is necessary.-->
<!--=======================================================================-->

<xsl:stylesheet xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
                xmlns:xt="http://www.jclark.com/xt"
		        version="1.0">

<!-- TMDoublePQ.xsl
*******************************************************************************
*  Alexandr Korlyukov.                                                        *
*     The interpreter of Turing machine interprets a concrete Turing machine. *
*     Initially, the concrete machine is put inside a Program                 *
*     ( i.e. the concrete machine is just a part of this XSLT-program).       *
*                                                                             *
*     The Instruction has the form                                            *
*     (CurrState   CurrSymb   NextSymb   NextState   Move)                    *
*     The instruction is executed if the machine is in the configuration      *
*     (CurrState   CurrSymb). That is to say, its internal state is           *
*     the CurrState and the symbol scanned under the head is the CurrSymb.    *
*     The execution consists in overwriting the cell's contents under the     *
*     head with the symbol NextSymb, in moving the head from the current cell *
*     to its adjacent neighbor in the direction indicated by the Move and in  *
*     in changing the internal current state with the NextState.              *
*     A program consists of a finite number of the instructions. There exists *
*     at least one instruction with the start state "start". There can be     *
*     instructions with the finish state "stop".                              *
*     The program starts with an instruction with the start state.            *
*     The execution of the program consists in stepwise executing of          *
*     the instructions.                                                       *
*     The input to the TM is a finite array of rightward cells.               *
*******************************************************************************
-->

<!-- The concrete Turing machine: replacement of Ps with double Qs on the tape.
-->

<!-- ****************************************************** -->
<!--  The interpreter itself.                               -->
<!-- ****************************************************** -->

<xsl:template match="Go">
	<xsl:call-template name="Go2">
	<xsl:with-param name="TMS">
	<TMState>
        <Instruction CurrState="start"    CurrSymb="B" NextSymb="B" NextState="stop"     Movement="right">
        <Instruction CurrState="start"    CurrSymb="Q" NextSymb="Q" NextState="start"    Movement="right">
        <Instruction CurrState="start"    CurrSymb="P" NextSymb="Q" NextState="moveleft" Movement="left" >
        <Instruction CurrState="moveleft" CurrSymb="Q" NextSymb="Q" NextState="moveleft" Movement="left" >
        <Instruction CurrState="moveleft" CurrSymb="B" NextSymb="Q" NextState="start"    Movement="right">
        </Instruction>
        </Instruction>
        </Instruction>
        </Instruction>
        </Instruction>
        <!-- The end of the concrete Turing machine. -->
		<State>start</State>
		<LeftTape>
		<Nod><Cell>B</Cell><Nod><Cell>B</Cell>
		<Nod><N/></Nod>
		</Nod></Nod>
		</LeftTape>
		<xsl:copy-of select="Symbol"/>
		<xsl:copy-of select="RightTape"/>
	</TMState>
	</xsl:with-param>
	</xsl:call-template>

</xsl:template>

<!--===============================================-->
<!--        The head template.                     -->
<!--===============================================-->

<xsl:template name="Go2"> 
<xsl:param name="TMS"/>
<xsl:for-each select="xt:node-set($TMS)/TMState">

<xsl:choose>

<xsl:when test="State='stop'">
    <tm>
	<xsl:copy-of select="LeftTape"/>
	<xsl:copy-of select="Symbol"/>
	<xsl:copy-of select="RightTape"/>
    </tm>
</xsl:when>

<xsl:otherwise>
	<xsl:call-template name="Go2">
	<xsl:with-param name="TMS">
	<TMState>
	<xsl:copy-of select="Instruction"/>
		<xsl:call-template name="Step">
		<xsl:with-param name="TMS">
		<TMState>
			<xsl:copy-of select="Instruction"/>
			<xsl:copy-of select="State"/>
			<xsl:copy-of select="LeftTape"/>
			<xsl:copy-of select="Symbol"/>
			<xsl:copy-of select="RightTape"/>
		</TMState>
		</xsl:with-param>
		</xsl:call-template>
	</TMState>
	</xsl:with-param>
	</xsl:call-template>
</xsl:otherwise>

</xsl:choose>
</xsl:for-each>
</xsl:template>

<!--===============================================-->
<!--    One step of the Turing machine             -->
<!--===============================================-->

<xsl:template name="Step">
  <xsl:param name="TMS"/>
<xsl:for-each select="xt:node-set($TMS)/TMState">

<xsl:choose>

<xsl:when test="Instruction/@CurrState=State">
	<xsl:choose>
	<xsl:when test="Instruction/@CurrSymb=Symbol">
		<xsl:choose>
		<xsl:when test="Instruction/@Movement='right'">
			<State>
				<xsl:value-of select="Instruction/@NextState"/>
			</State>
			<LeftTape>
				<Nod>
				<Cell>
				<xsl:value-of select="Instruction/@NextSymb"/>
				</Cell>
				<xsl:copy-of select="LeftTape/Nod"/>
				</Nod>
			</LeftTape>
			<Symbol>
				<xsl:value-of select="RightTape/Nod/Cell"/>
			</Symbol>
			<RightTape>
				<Nod>
				<xsl:for-each select="RightTape/Nod/Nod">
				<xsl:apply-templates/>
				</xsl:for-each>
				</Nod>
			</RightTape>
		</xsl:when>

		<xsl:when test="Instruction/@Movement='left'">
			<State>
				<xsl:value-of select="Instruction/@NextState"/>
			</State>
			<LeftTape>
				<Nod>
				<xsl:for-each select="LeftTape/Nod/Nod">
				<xsl:apply-templates/>
				</xsl:for-each>
				</Nod>
			</LeftTape>
			<Symbol>
				<xsl:value-of select="LeftTape/Nod/Cell"/>
			</Symbol>
			<RightTape>
				<Nod>
				<Cell>
				<xsl:value-of select="Instruction/@NextSymb"/>
				</Cell>
				<xsl:copy-of select="RightTape/Nod"/>
				</Nod>
			</RightTape>
		</xsl:when>
		</xsl:choose>
	</xsl:when>

	<xsl:otherwise>
		<xsl:call-template name="Step">
		<xsl:with-param name="TMS">
		<TMState>
			<xsl:copy-of select="Instruction/Instruction"/>
			<xsl:copy-of select="State"/>
			<xsl:copy-of select="LeftTape"/>
			<xsl:copy-of select="Symbol"/>
			<xsl:copy-of select="RightTape"/>
		</TMState>
		</xsl:with-param>
		</xsl:call-template>
	</xsl:otherwise>
	</xsl:choose>
</xsl:when>

<xsl:otherwise>
	<xsl:call-template name="Step">
	<xsl:with-param name="TMS">
	<TMState>
		<xsl:copy-of select="Instruction/Instruction"/>
		<xsl:copy-of select="State"/>
		<xsl:copy-of select="LeftTape"/>
		<xsl:copy-of select="Symbol"/>
		<xsl:copy-of select="RightTape"/>
	</TMState>
	</xsl:with-param>
	</xsl:call-template>
</xsl:otherwise>

</xsl:choose>
</xsl:for-each>
</xsl:template>

<!--===============================================-->
<!--      Processing of the end of the tape        -->
<!--===============================================-->

<xsl:template match="N">
    <Cell>B</Cell>
    <Nod><Cell>B</Cell>
    <Nod><N/>
    </Nod></Nod>
</xsl:template>

<xsl:template match="Nod">
     <xsl:copy-of select="."/>
</xsl:template>

<xsl:template match="Cell">
    <xsl:copy-of select="."/>
</xsl:template>

<!-- ****************************************************** -->
<!--                 The end.                               -->
<!-- ****************************************************** -->

</xsl:stylesheet>
