/* -*- Mode:C++; c-file-style:"gnu"; indent-tabs-mode:nil; -*- */
/**
 * Copyright (c) 2011-2015  Regents of the University of California.
 *
 * This file is part of ndnSIM. See AUTHORS for complete list of ndnSIM authors and
 * contributors.
 *
 * ndnSIM is free software: you can redistribute it and/or modify it under the terms
 * of the GNU General Public License as published by the Free Software Foundation,
 * either version 3 of the License, or (at your option) any later version.
 *
 * ndnSIM is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 * without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 * PURPOSE.  See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with
 * ndnSIM, e.g., in COPYING.md file.  If not, see <http://www.gnu.org/licenses/>.
 **/

// cabeee-custom-app-consumerServiceDiscovery.cpp

#include "cabeee-custom-app-consumerServiceDiscovery.hpp"
//#include "cabeee-dag-forwarder-common.hpp"

#include "ns3/ptr.h"
#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/packet.h"
#include "ns3/string.h"

#include "ns3/ndnSIM/helper/ndn-stack-helper.hpp"
#include "ns3/ndnSIM/helper/ndn-fib-helper.hpp"

#include "ns3/random-variable-stream.h"


#include <fstream>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

//#include "ns3/integer.h"
#include "ns3/uinteger.h"
#include "ns3/double.h"
#include <thread>
#include <chrono>

//#include "ns3/ndnSIM/ndn-cxx/ndn-cxx/encoding/encoder.hpp"
//#include "ns3/ndnSIM/ndn-cxx/ndn-cxx/encoding/block.hpp"
//#include "ns3/ndnSIM/ndn-cxx/encoding/tlv.hpp"
//#include "ns3/ndnSIM/ndn-cxx/encoding/block-helpers.hpp"


NS_LOG_COMPONENT_DEFINE("CustomAppConsumerServiceDiscovery");

namespace ns3 {

NS_OBJECT_ENSURE_REGISTERED(CustomAppConsumerServiceDiscovery);

// register NS-3 type
TypeId
CustomAppConsumerServiceDiscovery::GetTypeId()
{
  static TypeId tid = TypeId("CustomAppConsumerServiceDiscovery")
    .SetParent<ndn::App>()
    .AddConstructor<CustomAppConsumerServiceDiscovery>()
    .AddAttribute("Prefix", "Requested prefix", StringValue("/dumb-interest"),
                    ndn::MakeNameAccessor(&CustomAppConsumerServiceDiscovery::m_prefix), ndn::MakeNameChecker())
    .AddAttribute("Service", "Requested service", StringValue("/dumb-service"),
                    ndn::MakeNameAccessor(&CustomAppConsumerServiceDiscovery::m_service), ndn::MakeNameChecker())
    .AddAttribute("Workflow", "Requested workflow", StringValue("/workflows/dummy-workflow"),
                    MakeStringAccessor(&CustomAppConsumerServiceDiscovery::m_dagPath), MakeStringChecker())
    .AddAttribute("Orchestrate", "Requested orchestration", UintegerValue(0),
                    MakeUintegerAccessor(&CustomAppConsumerServiceDiscovery::m_orchestrate), MakeUintegerChecker<uint16_t>())
    .AddAttribute("SDName", "Requested service discovery type", StringValue("/dumb-SDName"),
                    ndn::MakeNameAccessor(&CustomAppConsumerServiceDiscovery::m_SDName), ndn::MakeNameChecker())
    .AddAttribute("ServiceDiscovery", "Requested forwarding optimization", UintegerValue(0),
                    MakeUintegerAccessor(&CustomAppConsumerServiceDiscovery::m_serviceDiscovery), MakeUintegerChecker<uint16_t>())
    .AddAttribute("ResourceUtilization", "Requested forwarding optimization", UintegerValue(0),
                    MakeUintegerAccessor(&CustomAppConsumerServiceDiscovery::m_resourceUtilization), MakeUintegerChecker<uint16_t>())
    .AddAttribute("ResourceAllocation", "Requested forwarding optimization", UintegerValue(0),
                    MakeUintegerAccessor(&CustomAppConsumerServiceDiscovery::m_resourceAllocation), MakeUintegerChecker<uint16_t>())
    .AddAttribute("AllocationReuse", "Requested forwarding optimization", UintegerValue(0),
                    MakeUintegerAccessor(&CustomAppConsumerServiceDiscovery::m_allocationReuse), MakeUintegerChecker<uint16_t>())
    .AddAttribute("ScheduleCompaction", "Requested forwarding optimization", UintegerValue(0),
                    MakeUintegerAccessor(&CustomAppConsumerServiceDiscovery::m_scheduleCompaction), MakeUintegerChecker<uint16_t>())
    .AddAttribute("SDstartTimeOffset", "Requested forwarding optimization", TimeValue(Seconds(1)),
                    MakeTimeAccessor(&CustomAppConsumerServiceDiscovery::m_SDstartTimeOffset), MakeTimeChecker())
    .AddAttribute("WFstartTimeOffset", "Requested forwarding optimization", TimeValue(Seconds(2)),
                    MakeTimeAccessor(&CustomAppConsumerServiceDiscovery::m_WFstartTimeOffset), MakeTimeChecker())
    .AddAttribute("Frequency", "Average number of interests per second - frequency", DoubleValue(10),
                    MakeDoubleAccessor(&CustomAppConsumerServiceDiscovery::m_frequency), MakeDoubleChecker<double>())
    .AddAttribute("NumInterests", "Total number of interests to generate", UintegerValue(1),
                    MakeUintegerAccessor(&CustomAppConsumerServiceDiscovery::m_numInterests), MakeUintegerChecker<uint16_t>())
    .AddAttribute("Poisson", "Use Poisson Process to generate interests", UintegerValue(0),
                    MakeUintegerAccessor(&CustomAppConsumerServiceDiscovery::m_poisson), MakeUintegerChecker<uint16_t>())
    .AddAttribute("SDTimeoutComputationMultiplier", "SD timeout computation multiplier", DoubleValue(10),
                    MakeDoubleAccessor(&CustomAppConsumerServiceDiscovery::m_SDtimeoutComputationMultiplier), MakeDoubleChecker<double>());
  return tid;
}

CustomAppConsumerServiceDiscovery::CustomAppConsumerServiceDiscovery()
  : m_isRunning(false)
{
}

// Processing upon start of the application
void
CustomAppConsumerServiceDiscovery::StartApplication()
{
  // initialize ndn::App
  ndn::App::StartApplication();
  m_isRunning = true;
  m_SDrunning = false;
  m_WFrunning = false;
  m_appStartTime = Simulator::Now();

  // Build the cached URI strings ONCE. m_prefix/m_service/m_SDName are ns-3 Attributes that are
  // fixed by now and never reassigned, so their toUri() is constant for the whole run. Must be set
  // before anything below uses them.
  m_prefixUri  = m_prefix.ndn::Name::toUri();
  m_serviceUri = m_service.ndn::Name::toUri();
  m_SDNameUri  = m_SDName.ndn::Name::toUri();

  // Add entry to FIB for `/prefix/sub`
  //ndn::FibHelper::AddRoute(GetNode(), "/prefix/sub", m_face, 0); //cabeee took this out, let the global router figure it out.
  // cabeee - I think this means: if any interest exists for /prefix/sub, forward to this application's
  // face, and install the forwarding rule in the node where this application is running.
  // This is why we must remove the line, otherwise the interest is simply fowarded back into the app???
  // Although I don't see the log entry for receiving an interest.

    NS_LOG_INFO("\n\n  - workflow start: " << m_WFstartTimeOffset.ToInteger(ns3::Time::NS) << " nanoseconds\n\n");

  // Schedule send of first interest
  if (m_serviceDiscovery == 0) // no service discovery
  {
    // Schedule send of first interest. If doing Poisson Process, the rest will be scheduled in succession after the data comes back for each one.
    Simulator::Schedule(m_WFstartTimeOffset, &CustomAppConsumerServiceDiscovery::SendInterest, this); //Time is relative from the current time, not from 0.
  }
  if (m_serviceDiscovery == 1) // perform original service discovery (performs allocations for services to run, uses scheduler release messages, supports schedule compaction, etc)
  {
    Simulator::Schedule(m_SDstartTimeOffset, &CustomAppConsumerServiceDiscovery::SendSDInterest, this); //Time is relative from the current time, not from 0.
    Simulator::Schedule(m_WFstartTimeOffset, &CustomAppConsumerServiceDiscovery::SendInterest, this);   //Time is relative from the current time, not from 0.
  }
  if (m_serviceDiscovery == 2) // perform FOSTER service discovery (uses current resource utilization for workflow EFT estimation)
  {
    // request only the first SD message. The WF request will be sent out as soon as we receive the SD data.
    // each WF request will be preceded by an SD.
    Simulator::Schedule(m_SDstartTimeOffset, &CustomAppConsumerServiceDiscovery::SendSDInterest, this); //Time is relative from the current time, not from 0.
  }
  m_interestNum = 1;
  //Simulator::Schedule(Seconds(2.0), &CustomAppConsumerServiceDiscovery::SendInterest, this);  //Time is relative from the current time, not from 0.
  //Simulator::Schedule(Seconds(3.0), &CustomAppConsumerServiceDiscovery::SendInterest, this);  //Time is relative from the current time, not from 0.
  //Simulator::Schedule(Seconds(4.0), &CustomAppConsumerServiceDiscovery::SendInterest, this);  //Time is relative from the current time, not from 0.
  //Simulator::Schedule(Seconds(5.0), &CustomAppConsumerServiceDiscovery::SendInterest, this);  //Time is relative from the current time, not from 0.
  //Simulator::Schedule(Seconds(6.0), &CustomAppConsumerServiceDiscovery::SendInterest, this);  //Time is relative from the current time, not from 0.
  //Simulator::Schedule(Seconds(7.0), &CustomAppConsumerServiceDiscovery::SendInterest, this);  //Time is relative from the current time, not from 0.
  //Simulator::Schedule(Seconds(8.0), &CustomAppConsumerServiceDiscovery::SendInterest, this);  //Time is relative from the current time, not from 0.
}

// Processing when application is stopped
void
CustomAppConsumerServiceDiscovery::StopApplication()
{
  m_isRunning = false;
  // cleanup ndn::App
  ndn::App::StopApplication();
}

void
CustomAppConsumerServiceDiscovery::SendSDInterest()
{
  if (!m_isRunning)
  {
    NS_LOG_WARN("Warning: trying to send Service Discovery interest while application is stopped!");
    return;
  }

  m_SDrunning = true;
  m_SDstartTime = Simulator::Now();

  /////////////////////////////////////
  // Sending one Interest packet out //
  /////////////////////////////////////

  // Create and configure ndn::Interest
  //auto interest = std::make_shared<ndn::Interest>("/prefix/sub");
  auto interest = std::make_shared<ndn::Interest>(m_prefix); // this name is just a placeholder
  Ptr<UniformRandomVariable> rand = CreateObject<UniformRandomVariable>();
  interest->setNonce(rand->GetValue(0, std::numeric_limits<uint32_t>::max()));
  interest->setInterestLifetime(ndn::time::seconds(540));
  interest->setMustBeFresh(true);

  

  std::ifstream f(m_dagPath);
  json dagObject = json::parse(f);
  dagObject = { {"dag", dagObject["dag"] } }; // strip away all items except the one called "dag". In some cases (with automatically generated workflows), the JSON workflow file may contain "services" as well.

  // here we generate just the first interest(s) according to the workflow
  // to do this, we must discover which services in the DAG are "sink" services (services which feed the end consumer)

  std::string sinkService;
  for (auto& x : dagObject["dag"].items())
  {
    for (auto& y : dagObject["dag"][x.key()].items())
    {
      if (y.key() == "/consumer")
      {
        sinkService = x.key();
      }
    }
  }


  //m_SDstartTimeOffset = Simulator::Now();
  // Convert to integer in milliseconds and then to string
  //int64_t SDstartTimeOffsetNS = m_SDstartTimeOffset.ToInteger(ns3::Time::NS);
  int64_t SDstartTimeOffsetNS = Simulator::Now().ToInteger(ns3::Time::NS);
  //std::stringstream ssSD_ns;
  //ssSD_ns << SDstartTimeOffsetNS << " ns";
  //ssSD_ns << SDstartTimeOffsetNS;
  dagObject["SDstartNS"] = SDstartTimeOffsetNS;

  //m_WFstartTimeOffset = Seconds(2.0);
  // Convert to integer in milliseconds and then to string
  int64_t WFstartTimeOffsetNS = m_WFstartTimeOffset.ToInteger(ns3::Time::NS);
  //std::stringstream ssWF_ns;
  //ssWF_ns << WFstartTimeOffsetNS << " ns";
  //ssWF_ns << WFstartTimeOffsetNS;
  //std::string timeStringNS = ssWF_ns.str();
  //std::cout << "SD Start Time in milliseconds: " << timeStringNS << std::endl;
  // NOTE ON KEY NAMES: every key below travels on the wire inside the SD interest's application
  // parameters, and is re-serialized by the NFD forwarder at every single hop of every leg, so the key
  // strings themselves cost real bandwidth. They were shortened for that reason. The scenario JSON
  // files still use the original long names - ndn-cabeee-generic reads those and passes the values in
  // as attributes, so old scenarios keep working untouched. Short name -> what it used to be called:
  //
  //   SDstartNS     <- serviceDiscoveryStartTimeNS      absolute time the SD process started
  //   WFstartNS     <- workflowStartTimeNS              absolute time the WF process is due to start
  //   SDtype        <- serviceDiscovery                 SD mode: 0 disabled, 1, or 2
  //   RU            <- resourceUtilization              0/1, factor node load into the EFT
  //   RA            <- resourceAllocation               0/1, reserve a CPU slot for the service
  //   AR            <- allocationReuse                  0/1, reuse a previously allocated slot
  //   SC            <- scheduleCompaction               0/1, left-pack the schedule after a release
  //   conName       <- consumerName                     which consumer this SD round belongs to
  //   iGenTime      <- interestGenerationTimestamp      identifies one SD round, used for dedup
  //   legNodeID     <- legOriginNodeID                  node that spawned this leg of the exploration
  //   hops          <- hopCounter                       hops so far, consumer through the whole chain
  //   legHops       <- legHopCounter                    hops so far within this leg only
  //   SDtimeoutCM   <- sdTimeoutComputationMultiplier   -1 disables the SD timeout, else the multiplier
  //
  // "dag", "head", "prevHash", "nodeID" and "faceIN" were left alone: the first two are read all over
  // the DAG pruning code and the rest are added by the forwarder, so renaming them buys little.
  dagObject["WFstartNS"] = WFstartTimeOffsetNS;
  dagObject["SDtype"] = m_serviceDiscovery;
  dagObject["RU"] = m_resourceUtilization;
  dagObject["RA"] = m_resourceAllocation;
  dagObject["AR"] = m_allocationReuse;
  dagObject["SC"] = m_scheduleCompaction;
  dagObject["conName"] = m_serviceUri;
  dagObject["iGenTime"] = Simulator::Now().ToInteger(ns3::Time::NS);
  dagObject["legNodeID"] = GetNode()->GetId(); // this consumer spawned this leg of the exploration. Re-stamped by each service-hosting node that asks for its own upstream input, so the NFD forwarder can tell independent legs apart from duplicate copies of the same leg.
  dagObject["hops"] = 0; // Used for debugging to keep track of the number of hops taken so far (from consumer up to root nodes). Perhaps we can use this for scoped interest propagation at some point.
  dagObject["legHops"] = 0; // hops within this leg only. Reset to 0 by whoever spawns a leg, so unlike hops it does not accumulate across the whole service chain.
  dagObject["SDtimeoutCM"] = m_SDtimeoutComputationMultiplier;


  //std::cout << "Consumer: Full DAG as read: " << std::setw(2) << dagObject << '\n';
  //std::cout << "Consumer: setting head to sinkService: " << sinkService << '\n';

  if (m_orchestrate == 0) {
    dagObject["head"] = sinkService;
    //interest->setName(m_prefixUri + sinkService);
    //interest->setName(m_prefixUri + "/serviceDiscovery" + sinkService);
    interest->setName(m_prefixUri + m_SDNameUri + sinkService + m_serviceUri);

    bool consumerFound = false;
    // now we remove the entry that has the sinkService feeding the consumer. It is not needed, and can't be in the dag if we want caching of intermediate results to work.
    for (auto& x : dagObject["dag"].items())
    {
      //std::cout << "Checking x.key: " << (std::string)x.key() << '\n';
      for (auto& y : dagObject["dag"][x.key()].items())
      {
        //std::cout << "Checking y.key: " << (std::string)y.key() << '\n';
        //if (y.key() == m_serviceUri)
        if (y.key() == "/consumer")
        {
          dagObject["dag"].erase(x.key());
          consumerFound = true;
          break;
        }
      }
      if (consumerFound == true)
        break;
    }
  }
  else if (m_orchestrate == 1){ // orchestration method A
    //dagObject["head"] = "/serviceOrchestration";
    //interest->setName(m_prefixUri + "/serviceOrchestration");
    NS_LOG_ERROR("ERROR, this should not happen. m_orchestrate value is 1, and we don't support Service Discovery with Orchestrator A" << '\n');
  }
  else if (m_orchestrate == 2){ // orchestration method B
    //dagObject["head"] = "/serviceOrchestration/dag";
    //interest->setName(m_prefixUri + "/serviceOrchestration/dag");
    NS_LOG_ERROR("ERROR, this should not happen. m_orchestrate value is 2, and we don't support Service Discovery with Orchestrator B" << '\n');
  }
  else
  {
    NS_LOG_ERROR("ERROR, this should not happen. m_orchestrate value set out of bounds!" << '\n');
    return;
  }


  //std::cout << "Consumer: DAG as trimmed for first interest: " << std::setw(2) << dagObject << '\n';

  std::string dagString = dagObject.dump();
  // in order to convert from std::string to a char[] datatype we do the following (https://stackoverflow.com/questions/7352099/stdstring-to-char):
  char *dagStringParameter = new char[dagString.length() + 1];
  strcpy(dagStringParameter, dagString.c_str());

  size_t length = strlen(dagStringParameter);


  interest->setApplicationParameters((const uint8_t *)dagStringParameter, length);
  delete[] dagStringParameter;


  //NS_LOG_DEBUG("Consumer: Interest parameters being sent: " << dagStringParameter);
  //auto dagParameterFromInterest = interest->getApplicationParameters();
  //NS_LOG_DEBUG("Consumer: Interest parameters being sent: " << dagParameterFromInterest);


  NS_LOG_DEBUG("Sending Interest packet for " << *interest);

  NS_LOG_INFO("Starting SD for " << m_service);

  // Call trace (for logging purposes)
  m_transmittedInterests(interest, this, m_face);

  m_appLink->onReceiveInterest(*interest);

}

void
CustomAppConsumerServiceDiscovery::SendInterest()
{
  if (!m_isRunning)
  {
    NS_LOG_WARN("Warning: trying to send interest while application is stopped!");
    return;
  }

  // if we are trying to run the workflow before service discovery finishes, report an error and abort.
  if(m_SDrunning == true)
  {
    //NS_LOG_ERROR("\n\n  ERROR!!! Workflow started before Service Discovery process finished!" << "\n\n");
    NS_LOG_ERROR("\n\n  ERROR!!! (SendInterest) Workflow started before Service Discovery process finished! Current time: " << Simulator::Now().GetNanoSeconds() << " nanoseconds, WF start time: " << m_WFstartTimeOffset.ToInteger(ns3::Time::NS) << " nanoseconds." << "\n\n");
    NS_LOG_ERROR("\n\n  TO FIX ERROR: change the worflow start time for this scenario to be a little later, to allow SD to finish." << "\n\n");
    //Simulator::Stop(Simulator::Now()); // end the simulation as soon as we receive this data packet, no need to keep going.
    return;
  }

  m_WFrunning = true;
  ///now = Simulator::Now();
  m_WFstartTime = Simulator::Now();

  /////////////////////////////////////
  // Sending one Interest packet out //
  /////////////////////////////////////

  // Create and configure ndn::Interest
  //auto interest = std::make_shared<ndn::Interest>("/prefix/sub");
  auto interest = std::make_shared<ndn::Interest>(m_prefix); // this name is just a placeholder
  Ptr<UniformRandomVariable> rand = CreateObject<UniformRandomVariable>();
  interest->setNonce(rand->GetValue(0, std::numeric_limits<uint32_t>::max()));
  interest->setInterestLifetime(ndn::time::seconds(540));
  interest->setMustBeFresh(true);


  std::ifstream f(m_dagPath);
  json dagObject = json::parse(f);
  dagObject = { {"dag", dagObject["dag"] } }; // strip away all items except the one called "dag". In some cases (with automatically generated workflows), the JSON workflow file may contain "services" as well.

  // here we generate just the first interest(s) according to the workflow
  // to do this, we must discover which services in the DAG are "sink" services (services which feed the end consumer)

  std::string sinkService;
  for (auto& x : dagObject["dag"].items())
  {
    for (auto& y : dagObject["dag"][x.key()].items())
    {
      if (y.key() == "/consumer")
      {
        sinkService = x.key();
      }
    }
  }


  //std::cout << "Consumer: Full DAG as read: " << std::setw(2) << dagObject << '\n';
  //std::cout << "Consumer: setting head to sinkService: " << sinkService << '\n';

  if (m_orchestrate == 0) {
    dagObject["head"] = sinkService;
    interest->setName(m_prefixUri + sinkService);

    bool consumerFound = false;
    // now we remove the entry that has the sinkService feeding the consumer. It is not needed, and can't be in the dag if we want caching of intermediate results to work.
    for (auto& x : dagObject["dag"].items())
    {
      //std::cout << "Checking x.key: " << (std::string)x.key() << '\n';
      for (auto& y : dagObject["dag"][x.key()].items())
      {
        //std::cout << "Checking y.key: " << (std::string)y.key() << '\n';
        //if (y.key() == m_serviceUri)
        if (y.key() == "/consumer")
        {
          dagObject["dag"].erase(x.key());
          consumerFound = true;
          break;
        }
      }
      if (consumerFound == true)
        break;
    }
  }
  else if (m_orchestrate == 1){ // orchestration method A
    dagObject["head"] = "/serviceOrchestration";
    interest->setName(m_prefixUri + "/serviceOrchestration");
  }
  else if (m_orchestrate == 2){ // orchestration method B
    dagObject["head"] = "/serviceOrchestration/dag";
    interest->setName(m_prefixUri + "/serviceOrchestration/dag");
  }
  else
  {
    NS_LOG_ERROR("ERROR, this should not happen. m_orchestrate value set out of bounds!" << '\n');
    return;
  }


  //std::cout << "Consumer: DAG as trimmed for first interest: " << std::setw(2) << dagObject << '\n';

  std::string dagString = dagObject.dump();
  // in order to convert from std::string to a char[] datatype we do the following (https://stackoverflow.com/questions/7352099/stdstring-to-char):
  char *dagStringParameter = new char[dagString.length() + 1];
  strcpy(dagStringParameter, dagString.c_str());


  //add dagStringParameter as custom parameter to interest packet
  size_t length = strlen(dagStringParameter);



  interest->setApplicationParameters((const uint8_t *)dagStringParameter, length);
  delete[] dagStringParameter;



  //NS_LOG_DEBUG("Consumer: Interest parameters being sent: " << dagStringParameter);
  //auto dagParameterFromInterest = interest->getApplicationParameters();
  //NS_LOG_DEBUG("Consumer: Interest parameters being sent: " << dagParameterFromInterest);


  NS_LOG_DEBUG("Sending Interest packet for " << *interest);

  NS_LOG_INFO("Starting WF for " << m_service);

  // Call trace (for logging purposes)
  m_transmittedInterests(interest, this, m_face);

  m_appLink->onReceiveInterest(*interest);

}

// Callback that will be called when Interest arrives
void
CustomAppConsumerServiceDiscovery::OnInterest(std::shared_ptr<const ndn::Interest> interest)
{
  ndn::App::OnInterest(interest);

  NS_LOG_DEBUG("Received Interest packet for " << interest->getName());

  // Note that Interests send out by the app will not be sent back to the app !

  auto data = std::make_shared<ndn::Data>(interest->getName());
  data->setFreshnessPeriod(ndn::time::milliseconds(3000));
  data->setContent(std::make_shared< ::ndn::Buffer>(1024));
  ndn::StackHelper::getKeyChain().sign(*data);

  NS_LOG_DEBUG("Sending Data packet for " << data->getName());

  // Call trace (for logging purposes)
  m_transmittedDatas(data, this, m_face);

  m_appLink->onReceiveData(*data);
}

// Callback that will be called when Data arrives
void
CustomAppConsumerServiceDiscovery::OnData(std::shared_ptr<const ndn::Data> data)
{
  NS_LOG_DEBUG("Receiving Data packet for " << data->getName());


  //if (data->getName().ndn::Name::getPrefix(-1).getSubName(1,1).ndn::Name::toUri() == "/serviceDiscovery")
  if (data->getName().ndn::Name::getPrefix(-1).getSubName(1,1).ndn::Name::toUri() == m_SDName)
  {
    if (m_serviceDiscovery == 1 && m_poisson == 0)
    //if ((m_serviceDiscovery == 1 || m_serviceDiscovery == 2) && m_poisson == 0)
    {
      NS_LOG_INFO("\n\n      CONSUMER: Service Discovery DATA received for name " << data->getName() << std::endl << "\n\n");
      m_SDendTime = Simulator::Now();
      Time serviceDiscoveryLatency = m_SDendTime - m_SDstartTimeOffset;
      NS_LOG_INFO("\n  SD Latency: " <<  serviceDiscoveryLatency.GetMilliSeconds() << " milliseconds." << std::endl);
      NS_LOG_INFO("\n  SD Latency: " <<  serviceDiscoveryLatency.GetMicroSeconds() << " microseconds." << std::endl);
      NS_LOG_INFO("\n  SD Latency: " <<  serviceDiscoveryLatency.GetNanoSeconds() << " nanoseconds." << std::endl);

      std::string dataPacketString;
      dataPacketString = (const char *)data->getContent().value();
      json dataPacketContents = json::parse(dataPacketString);
      NS_LOG_INFO("\n\nData received - absolute EFT:   " << dataPacketContents["EFT"] << " nanoseconds\n");
      int64_t workflowLatency_ns = dataPacketContents["EFT"].get<int64_t>() - m_WFstartTimeOffset.ToInteger(ns3::Time::NS);
      NS_LOG_INFO("\n\n  WF Latency estimated by SD: " << workflowLatency_ns/1000 << " microseconds. " << workflowLatency_ns/1000000 << " milliseconds.\n\n");

      // IF this is an SD data packet, then begin the normal consumer workflow request (call CustomAppConsumerServiceDiscovery::SendInterest())
      //CustomAppConsumerServiceDiscovery::SendInterest();
      // We no longer start the WF as soon as SD is done. We instead use the WF start time from the JSON file.

      m_SDrunning = false;

      // if we have already started the workflow, report an error. (if current time is past the workflow start time)
      Time timeNow = Simulator::Now();
      //if (timeNow > (m_WFstartTimeOffset + m_appStartTime))
      if (timeNow > m_WFstartTimeOffset)
      {
        //NS_LOG_ERROR("\n\n  ERROR!!! Workflow started before Service Discovery process finished!" << "\n\n");
        NS_LOG_ERROR("\n\n  ERROR!!! (OnData) Workflow started before Service Discovery process finished! Current time: " << Simulator::Now().GetSeconds() << ", WF start time: " << m_WFstartTimeOffset.ToInteger(ns3::Time::S) << " seconds." << "\n\n");
        NS_LOG_ERROR("\n\n  TO FIX ERROR: change the worflow start time for this scenario to be a little later, to allow SD to finish." << "\n\n");
        //Simulator::Stop(Simulator::Now()); // end the simulation as soon as we receive this data packet, no need to keep going.
        return;
      }
    }
    //else if (m_serviceDiscovery == 2 && m_poisson == 1)
    else if (m_serviceDiscovery == 2)
    {
      NS_LOG_INFO("\n\n      CONSUMER: Service Discovery DATA # " << m_interestNum << "/" << m_numInterests << " received for name " << data->getName() << " for consumer service " << m_serviceUri  << std::endl << "\n\n");
      m_SDendTime = Simulator::Now();
      Time serviceDiscoveryLatency = m_SDendTime - m_SDstartTime;
      NS_LOG_INFO("  SD Latency: " <<  serviceDiscoveryLatency.GetMilliSeconds() << " milliseconds." << std::endl);
      NS_LOG_INFO("  SD Latency: " <<  serviceDiscoveryLatency.GetMicroSeconds() << " microseconds." << std::endl);
      NS_LOG_INFO("  SD Latency: " <<  serviceDiscoveryLatency.GetNanoSeconds() << " nanoseconds." << std::endl);
      NS_LOG_INFO("  SD Latency for consumer node " << GetNode()->GetId() << ", service " << m_serviceUri << ", interest # " << m_interestNum << "/" << m_numInterests << ": " <<  serviceDiscoveryLatency.GetMilliSeconds() << " milliseconds." << std::endl);
      NS_LOG_INFO("  SD Latency for consumer node " << GetNode()->GetId() << ", service " << m_serviceUri << ", interest # " << m_interestNum << "/" << m_numInterests << ": " <<  serviceDiscoveryLatency.GetMicroSeconds() << " microseconds." << std::endl);
      NS_LOG_INFO("  SD Latency for consumer node " << GetNode()->GetId() << ", service " << m_serviceUri << ", interest # " << m_interestNum << "/" << m_numInterests << ": " <<  serviceDiscoveryLatency.GetNanoSeconds() << " nanoseconds." << std::endl);

      std::string dataPacketString;
      dataPacketString = (const char *)data->getContent().value();
      json dataPacketContents = json::parse(dataPacketString);
      NS_LOG_INFO("\n\nData received - absolute EFT:   " << dataPacketContents["EFT"] << " nanoseconds\n");
      //int64_t workflowLatency_ns = dataPacketContents["EFT"].get<int64_t>() - m_WFstartTime.ToInteger(ns3::Time::NS);
      int64_t workflowLatency_ns = dataPacketContents["EFT"].get<int64_t>() - m_WFstartTimeOffset.ToInteger(ns3::Time::NS);
      NS_LOG_INFO("\n\n  WF Latency estimated by SD: " << workflowLatency_ns/1000 << " microseconds. " << workflowLatency_ns/1000000 << " milliseconds.\n\n");

      NS_LOG_INFO("Ending SD for " << m_service);

      // IF this is an SD data packet for m_serviceDiscovery == 2, then begin the workflow request (call CustomAppConsumerServiceDiscovery::SendInterest())
      m_SDrunning = false;
      CustomAppConsumerServiceDiscovery::SendInterest();

    }

  }
  // else, it's a final workflow data packet, so just report the result and see if there are more requests to be made
  else
  {
    if (m_poisson == 0) // we are running an experiment with only 1 WF request (not Poisson Process)
    {

      NS_LOG_INFO("\n\n      CONSUMER: DATA received for name " << data->getName() << std::endl << "\n\n");

      m_WFrunning = false;
      m_WFendTime = Simulator::Now();
      Time serviceLatency = m_WFendTime - m_WFstartTime - m_appStartTime;
      NS_LOG_INFO("\n  WF Latency: " <<  serviceLatency.GetMilliSeconds() << " milliseconds." << std::endl);
      NS_LOG_INFO("\n  WF Latency: " <<  serviceLatency.GetMicroSeconds() << " microseconds." << std::endl);
      NS_LOG_INFO("\n  WF Latency: " <<  serviceLatency.GetNanoSeconds() << " nanoseconds." << std::endl);

  /*
      // this is a HACK. I need a better way to get to the first byte of the content. Right now, I'm just incrementing the pointer past the TLV type, and size.
      // and then getting to the first byte (which is all I'm using for data)
      ndn::Block myRxedBlock = data->getContent();
      //NS_LOG_DEBUG("\nCONSUMER: result = " << myRxedBlock << std::endl << "\n\n");
      uint8_t *pContent = (uint8_t *)(myRxedBlock.data()); // this points to the first byte, which is the TLV-TYPE (21 for data packet contet)
      pContent++;  // now this points to the second byte, containing 253 (0xFD), meaning size (1024) is expressed with 2 octets
      pContent++;  // now this points to the first size octet
      pContent++;  // now this points to the second size octet
      pContent++;  // now we are pointing at the first byte of the true content
  */

      //NS_LOG_DEBUG("Now reading it into string...");
      std::string dataPacketString;
      dataPacketString = (const char *)data->getContent().value();
      //NS_LOG_DEBUG("Data string received: " << dataPacketString);

      //NS_LOG_DEBUG("Now parsing it into JSON...");
      json dataPacketContents = json::parse(dataPacketString);
      //NS_LOG_DEBUG("Data received: " << dataPacketContents);

      int64_t finalResult = 0;
      finalResult = dataPacketContents["serviceOutput"];

      //NS_LOG_INFO("\n  The final answer is: " <<  (int)(*pContent) << std::endl << "\n\n");
      NS_LOG_INFO("\n  The final answer is: " <<  finalResult << std::endl << "\n\n");

      NS_LOG_INFO("Consumer stopping simulation at time " << Simulator::Now().GetSeconds());
      Simulator::Stop(Simulator::Now()); // end the simulation as soon as we receive this data packet, no need to keep going.
    }
    else if (m_poisson == 1) // we are running an experiment with many requests as a Poisson Process
    {
      //NS_LOG_DEBUG("Now reading it into string...");
      std::string dataPacketString;
      dataPacketString = (const char *)data->getContent().value();
      //NS_LOG_DEBUG("Data string received: " << dataPacketString);

      //NS_LOG_DEBUG("Now parsing it into JSON...");
      json dataPacketContents = json::parse(dataPacketString);
      //NS_LOG_DEBUG("Data received: " << dataPacketContents);

      int64_t finalResult = 0;
      finalResult = dataPacketContents["serviceOutput"];

      NS_LOG_INFO("  Final answer for consumer node    " << GetNode()->GetId() << ", service " << m_serviceUri << ", interest # " << m_interestNum << "/" << m_numInterests << ": " <<  finalResult << std::endl);

      m_WFrunning = false;
      m_WFendTime = Simulator::Now();
      Time serviceLatency = m_WFendTime - m_WFstartTime - m_appStartTime;
      NS_LOG_INFO("  WF Latency for consumer node " << GetNode()->GetId() << ", service " << m_serviceUri << ", interest # " << m_interestNum << "/" << m_numInterests << ": " <<  serviceLatency.GetMilliSeconds() << " milliseconds." << std::endl);
      NS_LOG_INFO("  WF Latency for consumer node " << GetNode()->GetId() << ", service " << m_serviceUri << ", interest # " << m_interestNum << "/" << m_numInterests << ": " <<  serviceLatency.GetMicroSeconds() << " microseconds." << std::endl);
      NS_LOG_INFO("  WF Latency for consumer node " << GetNode()->GetId() << ", service " << m_serviceUri << ", interest # " << m_interestNum << "/" << m_numInterests << ": " <<  serviceLatency.GetNanoSeconds() << " nanoseconds." << std::endl);


      NS_LOG_INFO("Ending WF for " << m_service);

      // now that the previous workflow interest has been satisfied, we can schedule the next one. We wait so that we don't have more
      // than one active request. Otherwise, we would need a more complex way of measuring the latency of concurrently running requests.
      if (m_interestNum < m_numInterests)
      {
        m_interestNum++;
        Ptr<RandomVariableStream> randomWaitTime;
        randomWaitTime = CreateObject<ExponentialRandomVariable>();                   // borrowed from ndn-consumer-cbr for exponential wait (Poisson process)
        randomWaitTime->SetAttribute("Mean", DoubleValue(1.0 / m_frequency));         // borrowed from ndn-consumer-cbr for exponential wait (Poisson process)
        randomWaitTime->SetAttribute("Bound", DoubleValue(50 * 1.0 / m_frequency));   // borrowed from ndn-consumer-cbr for exponential wait (Poisson process)
        // call the next SD request INSTEAD of the next WF request.
        //Simulator::Schedule(Seconds(randomWaitTime->GetValue()), &CustomAppConsumerServiceDiscovery::SendInterest, this); // wait random time before starting next interest. Time is relative from the current time, not from 0.
        if (m_serviceDiscovery == 0)
        {
          Simulator::Schedule(Seconds(randomWaitTime->GetValue()), &CustomAppConsumerServiceDiscovery::SendInterest, this); // wait random time before starting next WF interest. Time is relative from the current time, not from 0.
        }
        if (m_serviceDiscovery == 2)
        {
          Simulator::Schedule(Seconds(randomWaitTime->GetValue()), &CustomAppConsumerServiceDiscovery::SendSDInterest, this); // wait random time before starting next SD interest. Time is relative from the current time, not from 0.
        }
      }
      //else{
        //Simulator::Stop(Simulator::Now()); // end the simulation as soon as we receive this data packet, no need to keep going. This only applies if this is the ONLY consumer in our simulation
      //}
    }
  }

}

} // namespace ns3
